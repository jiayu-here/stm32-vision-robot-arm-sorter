#ifndef SERVO_CONTROL_H
#define SERVO_CONTROL_H

#include <stdbool.h>
#include <stdint.h>

/** @file servo_control.h @brief 五路舵机 PWM、目标角和轨迹插值接口。 */

/** 启动 TIM2/TIM3 PWM，并把五个通道输出到初始角。 */
void servo_init(void);
/** 设置单个通道目标角；index 0..4，角度会钳位到 0..180°。 */
void servo_set_target(uint8_t index, float angle_deg);
/** 一次设置底座、肩、肘、腕四个关节目标，不改变夹爪。 */
void servo_set_arm_targets(float base, float shoulder, float elbow, float wrist);
/** 每 20 ms 调用一次，使当前角以 SERVO_MAX_STEP_DEG 靠近目标角。 */
void servo_update_20ms(void);
/** 返回五个当前角，单位 0.1°，用于 STATUS 帧。 */
void servo_get_angles_deci(uint16_t output[5]);
/** 所有通道与目标差值不超过 tolerance_deg 时返回 true。 */
bool servo_targets_reached(float tolerance_deg);
/** 重新输出当前角对应 PWM；解除急停时使用。 */
void servo_enable(void);
/** 立即把五路 CCR 置 0；可在 EXTI 中断上下文调用。 */
void servo_emergency_off(void);

#endif
