#ifndef MAIN_H
#define MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f1xx_hal.h"

/** @file main.h @brief HAL 句柄、板级引脚和全局错误入口。 */

extern ADC_HandleTypeDef hadc1;
extern TIM_HandleTypeDef htim2;
extern TIM_HandleTypeDef htim3;
extern UART_HandleTypeDef huart1;

void HAL_TIM_MspPostInit(TIM_HandleTypeDef *timer);

/** 蓝板自带 PC13 LED，低电平点亮。 */
#define STATUS_LED_Pin GPIO_PIN_13
#define STATUS_LED_GPIO_Port GPIOC
/** 急停辅助触点，按下接地，下降沿 EXTI。 */
#define ESTOP_Pin GPIO_PIN_12
#define ESTOP_GPIO_Port GPIOB
/** 机械限位，触发时低电平。 */
#define LIMIT_Pin GPIO_PIN_13
#define LIMIT_GPIO_Port GPIOB
/** 有源蜂鸣器控制，建议通过 NPN 驱动。 */
#define BUZZER_Pin GPIO_PIN_14
#define BUZZER_GPIO_Port GPIOB

/** 不可恢复错误：关中断、清 PWM、打开蜂鸣器并永久停机。 */
void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif
