/**
 * @file servo_control.c
 * @brief 五路模拟舵机的 50 Hz PWM 和线性角度插值。
 *
 * TIM2 CH1..4 控制底座/肩/肘/腕，TIM3 CH1 控制夹爪。定时器计数
 * 频率为 1 MHz，所以 CCR 数值直接等于微秒脉宽。
 */
#include "servo_control.h"

#include "app_config.h"
#include "main.h"
#include <math.h>

typedef struct {
    TIM_HandleTypeDef *timer;
    uint32_t channel;
    float current_deg;
    float target_deg;
} ServoChannel;

/* 数组顺序是协议和状态帧的固定 ABI：base, shoulder, elbow, wrist, gripper。 */
static ServoChannel servos[SERVO_COUNT] = {
    {&htim2, TIM_CHANNEL_1, 90.0f, 90.0f},
    {&htim2, TIM_CHANNEL_2, 90.0f, 90.0f},
    {&htim2, TIM_CHANNEL_3, 90.0f, 90.0f},
    {&htim2, TIM_CHANNEL_4, 90.0f, 90.0f},
    {&htim3, TIM_CHANNEL_1, GRIPPER_OPEN_DEG, GRIPPER_OPEN_DEG},
};

static bool enabled = false;

static float clamp_angle(float value)
{
    /* 最终项目应根据每个关节机械限位进一步设置独立最小/最大角。 */
    if (value < 0.0f) {
        return 0.0f;
    }
    if (value > 180.0f) {
        return 180.0f;
    }
    return value;
}

static uint32_t angle_to_pulse(float angle)
{
    /* 线性映射：0°→500 us，180°→2500 us；不同舵机必须按规格调整。 */
    const float ratio = clamp_angle(angle) / 180.0f;
    return (uint32_t)(SERVO_MIN_PULSE_US + ratio * (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US) + 0.5f);
}

static void apply_servo(uint8_t index)
{
    if (enabled) {
        __HAL_TIM_SET_COMPARE(servos[index].timer, servos[index].channel, angle_to_pulse(servos[index].current_deg));
    }
}

void servo_init(void)
{
    /* 任一通道启动失败都不能继续运行，否则机械臂状态不可预测。 */
    if (HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1) != HAL_OK ||
        HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_2) != HAL_OK ||
        HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_3) != HAL_OK ||
        HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_4) != HAL_OK ||
        HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK) {
        Error_Handler();
    }
    servo_enable();
}

void servo_set_target(uint8_t index, float angle_deg)
{
    if (index < SERVO_COUNT) {
        servos[index].target_deg = clamp_angle(angle_deg);
    }
}

void servo_set_arm_targets(float base, float shoulder, float elbow, float wrist)
{
    servo_set_target(0, base);
    servo_set_target(1, shoulder);
    servo_set_target(2, elbow);
    servo_set_target(3, wrist);
}

void servo_update_20ms(void)
{
    for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
        const float difference = servos[i].target_deg - servos[i].current_deg;
        /* 每周期只走固定最大步长，避免目标角突变造成冲击和电流尖峰。 */
        if (fabsf(difference) <= SERVO_MAX_STEP_DEG) {
            servos[i].current_deg = servos[i].target_deg;
        } else {
            servos[i].current_deg += difference > 0.0f ? SERVO_MAX_STEP_DEG : -SERVO_MAX_STEP_DEG;
        }
        apply_servo(i);
    }
}

void servo_get_angles_deci(uint16_t output[5])
{
    for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
        output[i] = (uint16_t)(servos[i].current_deg * 10.0f + 0.5f);
    }
}

bool servo_targets_reached(float tolerance_deg)
{
    for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
        if (fabsf(servos[i].target_deg - servos[i].current_deg) > tolerance_deg) {
            return false;
        }
    }
    return true;
}

void servo_enable(void)
{
    enabled = true;
    for (uint8_t i = 0; i < SERVO_COUNT; ++i) {
        apply_servo(i);
    }
}

void servo_emergency_off(void)
{
    /* 直接清 CCR，不调用 Stop，便于解除急停时快速恢复当前角输出。 */
    enabled = false;
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 0);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, 0);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_3, 0);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_4, 0);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
}
