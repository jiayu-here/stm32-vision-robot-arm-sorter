/**
 * @file stm32f1xx_it.c
 * @brief Cortex 异常、USART1 和 PB12 急停中断入口。
 */
#include "main.h"

#include "robot_control.h"

void NMI_Handler(void)
{
}

void HardFault_Handler(void)
{
    /* 任何内核故障都进入统一的 PWM 关闭故障态。 */
    Error_Handler();
}

void MemManage_Handler(void)
{
    Error_Handler();
}

void BusFault_Handler(void)
{
    Error_Handler();
}

void UsageFault_Handler(void)
{
    Error_Handler();
}

void USART1_IRQHandler(void)
{
    /* HAL 最终回调 protocol.c 中的 HAL_UART_RxCpltCallback。 */
    HAL_UART_IRQHandler(&huart1);
}

void EXTI15_10_IRQHandler(void)
{
    /* EXTI12 属于 15_10 共用 IRQ，HAL 会判断实际挂起位。 */
    HAL_GPIO_EXTI_IRQHandler(ESTOP_Pin);
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == ESTOP_Pin) {
        /* ISR 版本只做常量时间操作：锁存标志并直接清五路 CCR。 */
        robot_emergency_stop_from_isr();
    }
}
