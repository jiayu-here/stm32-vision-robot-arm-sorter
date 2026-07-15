#ifndef ROBOT_CONTROL_H
#define ROBOT_CONTROL_H

#include <stdbool.h>
#include <stdint.h>

/** @file robot_control.h @brief 抓取动作状态机、急停和状态快照。 */

/**
 * 抓取状态。正常路径为：
 * IDLE→MOVE_ABOVE→DESCEND→GRIP→VERIFY→LIFT→MOVE_BIN→
 * BIN_DESCEND→RELEASE→HOME→IDLE。
 */
typedef enum {
    ROBOT_IDLE = 0,       /**< 空闲，可接受手动或 PICK 命令。 */
    ROBOT_MOVE_ABOVE,    /**< 移动到目标正上方的安全高度。 */
    ROBOT_DESCEND,       /**< 从安全高度下降到抓取 z。 */
    ROBOT_GRIP,          /**< 夹爪闭合并等待压力稳定。 */
    ROBOT_VERIFY,        /**< 判断 FSR，成功则抬升，失败则重试。 */
    ROBOT_LIFT,          /**< 抓住后抬回安全高度。 */
    ROBOT_MOVE_BIN,      /**< 在安全高度平移到分类箱上方。 */
    ROBOT_BIN_DESCEND,   /**< 下降到分类箱释放高度。 */
    ROBOT_RELEASE,       /**< 打开夹爪并上报成功。 */
    ROBOT_HOME,          /**< 回到 90/90/90/90 和夹爪张开。 */
    ROBOT_STOPPED,       /**< 急停锁存，PWM 已关闭。 */
    ROBOT_ERROR          /**< 保留的不可恢复错误状态。 */
} RobotState;

/**
 * 24 字节状态 payload。字段顺序和大小必须与 Python ``<BBHH5HII`` 一致。
 * flags bit0=busy，bit1=emergency_stop。
 */
typedef struct {
    uint8_t state;
    uint8_t flags;
    uint16_t pressure_raw;
    uint16_t voltage_mv;
    uint16_t joint_angles_deci[5];
    uint32_t completed_picks;
    uint32_t failed_picks;
} RobotStatusSnapshot;

/** 初始化状态机计数和初始目标角；调用前 PWM/传感器必须已经初始化。 */
void robot_init(void);
/** 状态机周期函数，必须由最高优先级 control 任务每 20 ms 调用。 */
void robot_update_20ms(void);
/** 验证坐标/类别并开始抓取；busy、急停或不可达时返回 false。 */
bool robot_start_pick(int16_t x_mm, int16_t y_mm, int16_t z_mm, uint8_t class_id);
/** 空闲时设置五个手动角，输入单位 0.1°；任一角 >1800 时拒绝。 */
bool robot_manual_joints(const uint16_t angles_deci[5]);
/** 请求张开夹爪并回到中位姿态。 */
void robot_home(void);
/** 任务上下文急停：临界区内关闭 PWM 并锁存 STOPPED。 */
void robot_emergency_stop(void);
/** EXTI 中断上下文急停，不调用任何 FreeRTOS API。 */
void robot_emergency_stop_from_isr(void);
/** 解除锁存、恢复 PWM 并自动开始回零。 */
void robot_clear_stop(void);
/** 除 IDLE、STOPPED、ERROR 外均视为 busy。 */
bool robot_is_busy(void);
/** 原子性要求较低的周期状态快照，供 telemetry 任务编码。 */
void robot_get_status(RobotStatusSnapshot *snapshot);

#endif
