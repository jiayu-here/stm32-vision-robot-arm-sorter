/**
 * @file robot_control.c
 * @brief 非阻塞抓取状态机、压力重试、回零和急停锁存。
 *
 * 本文件不使用 HAL_Delay。每次调用 robot_update_20ms() 只推进一步，
 * 使通信和传感任务在整个抓取过程中都能继续运行。动作完成条件同时包含
 * 最短等待时间和舵机接近目标，避免仅按时间盲目切状态。
 */
#include "robot_control.h"

#include "FreeRTOS.h"
#include "app_config.h"
#include "kinematics.h"
#include "protocol.h"
#include "sensors.h"
#include "servo_control.h"
#include "task.h"
#include <stddef.h>
#include <string.h>

typedef struct {
    float x_mm;
    float y_mm;
    float z_mm;
    uint8_t class_id;
    uint8_t retry_count;
} ActivePick;

/* 状态只由 control/comm/sensor 上下文访问；emergency_stopped 还会被 EXTI 修改。 */
static volatile bool emergency_stopped;
static RobotState state;
static TickType_t deadline;
static ActivePick active_pick;
static uint32_t completed_picks;
static uint32_t failed_picks;

static bool deadline_reached(void)
{
    /* 有符号差值写法可正确处理 FreeRTOS tick 计数器回绕。 */
    return (int32_t)(xTaskGetTickCount() - deadline) >= 0;
}

static void set_deadline(uint32_t delay_ms)
{
    deadline = xTaskGetTickCount() + pdMS_TO_TICKS(delay_ms);
}

static bool move_to(float x_mm, float y_mm, float z_mm)
{
    /* 每次移动都重新做工作空间和解析解检查，分类箱也不能绕过安全判断。 */
    ArmJointSolution solution;
    if (!kinematics_solve(x_mm, y_mm, z_mm, &solution)) {
        return false;
    }
    servo_set_arm_targets(solution.base_deg, solution.shoulder_deg, solution.elbow_deg, solution.wrist_deg);
    return true;
}

static void fail_pick(void)
{
    /* “失败”是完成态：上报一次、张开夹爪并安全回零，不自动接下一项。 */
    ++failed_picks;
    protocol_send_event(2);
    servo_set_target(4, GRIPPER_OPEN_DEG);
    servo_set_arm_targets(90.0f, 90.0f, 90.0f, 90.0f);
    state = ROBOT_HOME;
    set_deadline(1500);
}

static void start_lift(void)
{
    /* 验证压力成功后保持夹爪闭合，只改变四个关节到安全高度。 */
    if (!move_to(active_pick.x_mm, active_pick.y_mm, ARM_SAFE_Z_MM)) {
        fail_pick();
        return;
    }
    state = ROBOT_LIFT;
    set_deadline(1100);
}

static bool bin_coordinates(uint8_t class_id, float *x_mm, float *y_mm, float *z_mm)
{
    /* class_id 是协议固定值：1 红、2 蓝、3 黄。坐标集中在 app_config.h。 */
    static const float bins[3][3] = {
        {BIN_RED_X_MM, BIN_RED_Y_MM, BIN_RED_Z_MM},
        {BIN_BLUE_X_MM, BIN_BLUE_Y_MM, BIN_BLUE_Z_MM},
        {BIN_YELLOW_X_MM, BIN_YELLOW_Y_MM, BIN_YELLOW_Z_MM},
    };
    if (class_id < 1 || class_id > 3 || x_mm == NULL || y_mm == NULL || z_mm == NULL) {
        return false;
    }
    *x_mm = bins[class_id - 1][0];
    *y_mm = bins[class_id - 1][1];
    *z_mm = bins[class_id - 1][2];
    return true;
}

void robot_init(void)
{
    /* 初始化只设置目标值；servo_init 已经负责启动 PWM。 */
    emergency_stopped = false;
    state = ROBOT_IDLE;
    completed_picks = 0;
    failed_picks = 0;
    memset(&active_pick, 0, sizeof(active_pick));
    servo_set_arm_targets(90.0f, 90.0f, 90.0f, 90.0f);
    servo_set_target(4, GRIPPER_OPEN_DEG);
}

void robot_update_20ms(void)
{
    if (emergency_stopped) {
        /* 急停时不再调用插值，确保 CCR 保持 0，直到明确解除。 */
        state = ROBOT_STOPPED;
        return;
    }
    servo_update_20ms();

    float bin_x;
    float bin_y;
    float bin_z;
    switch (state) {
    case ROBOT_MOVE_ABOVE:
        /* 到目标正上方后再下降，避免平移路径扫到桌面物体。 */
        if (deadline_reached() && servo_targets_reached(3.0f)) {
            if (!move_to(active_pick.x_mm, active_pick.y_mm, active_pick.z_mm)) {
                fail_pick();
                break;
            }
            state = ROBOT_DESCEND;
            set_deadline(1000);
        }
        break;
    case ROBOT_DESCEND:
        /* 到抓取高度并稳定后闭合夹爪。 */
        if (deadline_reached() && servo_targets_reached(3.0f)) {
            servo_set_target(4, GRIPPER_CLOSED_DEG);
            state = ROBOT_GRIP;
            set_deadline(700);
        }
        break;
    case ROBOT_GRIP:
        /* 等待 700 ms，让舵机和 FSR 读数稳定。 */
        if (deadline_reached()) {
            state = ROBOT_VERIFY;
        }
        break;
    case ROBOT_VERIFY:
        if (sensors_pressure_raw() >= APP_PRESSURE_THRESHOLD) {
            /* 压力达标：认为物体仍在夹爪中，开始垂直抬升。 */
            start_lift();
        } else if (active_pick.retry_count < APP_MAX_PICK_RETRIES) {
            /*
             * 第一次重试 x+3 mm，第二次从新位置 x-6 mm（相对初始 x-3），
             * 同时 y+2 mm。小幅交错偏移可补偿视觉/回差误差，不扩大到
             * 可能碰撞的未知区域。
             */
            ++active_pick.retry_count;
            active_pick.x_mm += active_pick.retry_count == 1 ? 3.0f : -6.0f;
            active_pick.y_mm += 2.0f;
            servo_set_target(4, GRIPPER_OPEN_DEG);
            if (!move_to(active_pick.x_mm, active_pick.y_mm, ARM_SAFE_Z_MM)) {
                fail_pick();
                break;
            }
            protocol_send_event(3);
            state = ROBOT_MOVE_ABOVE;
            set_deadline(1000);
        } else {
            fail_pick();
        }
        break;
    case ROBOT_LIFT:
        /* 抬到安全高度后，在该高度平移到对应分类箱。 */
        if (deadline_reached() && servo_targets_reached(3.0f)) {
            if (!bin_coordinates(active_pick.class_id, &bin_x, &bin_y, &bin_z) ||
                !move_to(bin_x, bin_y, ARM_SAFE_Z_MM)) {
                fail_pick();
                break;
            }
            state = ROBOT_MOVE_BIN;
            set_deadline(1400);
        }
        break;
    case ROBOT_MOVE_BIN:
        /* 抵达箱体上方后才下降到释放高度。 */
        if (deadline_reached() && servo_targets_reached(3.0f)) {
            if (!bin_coordinates(active_pick.class_id, &bin_x, &bin_y, &bin_z) || !move_to(bin_x, bin_y, bin_z)) {
                fail_pick();
                break;
            }
            state = ROBOT_BIN_DESCEND;
            set_deadline(900);
        }
        break;
    case ROBOT_BIN_DESCEND:
        /* 位置稳定后张开夹爪，仍等待 600 ms 防止物体被带走。 */
        if (deadline_reached() && servo_targets_reached(3.0f)) {
            servo_set_target(4, GRIPPER_OPEN_DEG);
            state = ROBOT_RELEASE;
            set_deadline(600);
        }
        break;
    case ROBOT_RELEASE:
        /* 成功计数只在完成释放时增加；随后回零。 */
        if (deadline_reached()) {
            ++completed_picks;
            protocol_send_event(1);
            servo_set_arm_targets(90.0f, 90.0f, 90.0f, 90.0f);
            state = ROBOT_HOME;
            set_deadline(1500);
        }
        break;
    case ROBOT_HOME:
        /* 目标角和时间都满足才进入 IDLE，避免过早接受新任务。 */
        if (deadline_reached() && servo_targets_reached(3.0f)) {
            state = ROBOT_IDLE;
        }
        break;
    case ROBOT_IDLE:
    case ROBOT_STOPPED:
    case ROBOT_ERROR:
    default:
        break;
    }
}

bool robot_start_pick(int16_t x_mm, int16_t y_mm, int16_t z_mm, uint8_t class_id)
{
    /* 单任务执行：急停、非空闲或未知类别都会由 ACK 返回拒绝。 */
    if (emergency_stopped || state != ROBOT_IDLE || class_id < 1 || class_id > 3) {
        return false;
    }
    active_pick.x_mm = (float)x_mm;
    active_pick.y_mm = (float)y_mm;
    active_pick.z_mm = (float)z_mm;
    active_pick.class_id = class_id;
    active_pick.retry_count = 0;
    if (!move_to(active_pick.x_mm, active_pick.y_mm, ARM_SAFE_Z_MM)) {
        return false;
    }
    state = ROBOT_MOVE_ABOVE;
    set_deadline(1400);
    return true;
}

bool robot_manual_joints(const uint16_t angles_deci[5])
{
    /* 手动角仍做 0..180° 输入检查，但实机还应按关节设置更窄限位。 */
    if (emergency_stopped || state != ROBOT_IDLE || angles_deci == NULL) {
        return false;
    }
    for (uint8_t i = 0; i < 5; ++i) {
        if (angles_deci[i] > 1800) {
            return false;
        }
    }
    servo_set_arm_targets(angles_deci[0] / 10.0f, angles_deci[1] / 10.0f, angles_deci[2] / 10.0f, angles_deci[3] / 10.0f);
    servo_set_target(4, angles_deci[4] / 10.0f);
    return true;
}

void robot_home(void)
{
    /* 回零不是编码器寻零；它只是移动到经过装机标定的安全中位。 */
    if (emergency_stopped) {
        return;
    }
    servo_set_target(4, GRIPPER_OPEN_DEG);
    servo_set_arm_targets(90.0f, 90.0f, 90.0f, 90.0f);
    state = ROBOT_HOME;
    set_deadline(1500);
}

void robot_emergency_stop(void)
{
    /* 任务上下文使用 FreeRTOS 临界区，防止更新 CCR 时被控制任务抢占。 */
    taskENTER_CRITICAL();
    emergency_stopped = true;
    servo_emergency_off();
    taskEXIT_CRITICAL();
    state = ROBOT_STOPPED;
}

void robot_emergency_stop_from_isr(void)
{
    /* ISR 版本不能调用 taskENTER_CRITICAL 或阻塞 HAL，只写标志并清 CCR。 */
    emergency_stopped = true;
    servo_emergency_off();
}

void robot_clear_stop(void)
{
    /* 解除后不恢复急停前动作，统一回零，避免机械臂突然继续旧轨迹。 */
    emergency_stopped = false;
    servo_enable();
    robot_home();
}

bool robot_is_busy(void)
{
    return state != ROBOT_IDLE && state != ROBOT_STOPPED && state != ROBOT_ERROR;
}

void robot_get_status(RobotStatusSnapshot *snapshot)
{
    if (snapshot == NULL) {
        return;
    }
    snapshot->state = (uint8_t)state;
    /* flags bit0=busy，bit1=急停；Python 端按相同位定义解析。 */
    snapshot->flags = (robot_is_busy() ? 0x01U : 0U) | (emergency_stopped ? 0x02U : 0U);
    snapshot->pressure_raw = sensors_pressure_raw();
    snapshot->voltage_mv = sensors_voltage_mv();
    servo_get_angles_deci(snapshot->joint_angles_deci);
    snapshot->completed_picks = completed_picks;
    snapshot->failed_picks = failed_picks;
}
