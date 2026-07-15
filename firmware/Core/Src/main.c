/**
 * @file main.c
 * @brief STM32F103C8T6 时钟、外设初始化和 FreeRTOS 启动入口。
 *
 * 时钟：8 MHz HSE × 9 = 72 MHz；APB1=36 MHz，但 TIM2/TIM3 定时器
 * 时钟自动倍频为 72 MHz。预分频 71 后计数频率 1 MHz，PWM 周期
 * 19999 对应 20 ms。
 */
#include "main.h"

#include "FreeRTOS.h"
#include "app_config.h"
#include "app_tasks.h"
#include "protocol.h"
#include "robot_control.h"
#include "sensors.h"
#include "servo_control.h"
#include "task.h"

ADC_HandleTypeDef hadc1;
TIM_HandleTypeDef htim2;
TIM_HandleTypeDef htim3;
UART_HandleTypeDef huart1;

static void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_TIM2_Init(void);
static void MX_TIM3_Init(void);
static void MX_USART1_UART_Init(void);

int main(void)
{
    /* HAL_Init 复位外设并临时配置 SysTick；启动调度器后由 FreeRTOS 接管。 */
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_ADC1_Init();
    MX_TIM2_Init();
    MX_TIM3_Init();
    MX_USART1_UART_Init();

    /* F1 ADC 上电后先校准，减小 FSR 和电压换算的偏置误差。 */
    if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK) {
        Error_Handler();
    }
    /* 初始化依赖顺序：HAL 外设→执行器/传感器→状态机→协议→任务。 */
    servo_init();
    sensors_init();
    robot_init();
    protocol_init();
    protocol_start_receive();
    app_tasks_start();
    vTaskStartScheduler();
    /* 正常情况下永不返回；返回通常表示 FreeRTOS 无法分配空闲任务。 */
    Error_Handler();
}

static void SystemClock_Config(void)
{
    RCC_OscInitTypeDef oscillator = {0};
    RCC_ClkInitTypeDef clock = {0};

    /* 蓝板常见外部晶振为 8 MHz；实际板卡不同必须同步 HSE_VALUE。 */
    oscillator.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    oscillator.HSEState = RCC_HSE_ON;
    oscillator.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    oscillator.HSIState = RCC_HSI_ON;
    oscillator.PLL.PLLState = RCC_PLL_ON;
    oscillator.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    oscillator.PLL.PLLMUL = RCC_PLL_MUL9;
    if (HAL_RCC_OscConfig(&oscillator) != HAL_OK) {
        Error_Handler();
    }

    clock.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clock.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clock.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clock.APB1CLKDivider = RCC_HCLK_DIV2;
    clock.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clock, FLASH_LATENCY_2) != HAL_OK) {
        Error_Handler();
    }
}

static void MX_ADC1_Init(void)
{
    /* 软件每次选择一个通道，所以关闭扫描和连续转换。 */
    hadc1.Instance = ADC1;
    hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
    hadc1.Init.ContinuousConvMode = DISABLE;
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion = 1;
    if (HAL_ADC_Init(&hadc1) != HAL_OK) {
        Error_Handler();
    }
}

static void pwm_channel_config(TIM_HandleTypeDef *timer, uint32_t channel)
{
    /* 初始 1500 us 是多数 180° 舵机中位；servo_init 随后写实际角度。 */
    TIM_OC_InitTypeDef config = {0};
    config.OCMode = TIM_OCMODE_PWM1;
    config.Pulse = 1500;
    config.OCPolarity = TIM_OCPOLARITY_HIGH;
    config.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(timer, &config, channel) != HAL_OK) {
        Error_Handler();
    }
}

static void MX_TIM2_Init(void)
{
    /* PA0..PA3：底座、肩、肘、腕。 */
    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 71;
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = SERVO_PWM_PERIOD_US - 1U;
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_PWM_Init(&htim2) != HAL_OK) {
        Error_Handler();
    }
    pwm_channel_config(&htim2, TIM_CHANNEL_1);
    pwm_channel_config(&htim2, TIM_CHANNEL_2);
    pwm_channel_config(&htim2, TIM_CHANNEL_3);
    pwm_channel_config(&htim2, TIM_CHANNEL_4);
    HAL_TIM_MspPostInit(&htim2);
}

static void MX_TIM3_Init(void)
{
    /* PA6：夹爪。只配置 TIM3_CH1，PB0/PB1 留给 ADC。 */
    htim3.Instance = TIM3;
    htim3.Init.Prescaler = 71;
    htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim3.Init.Period = SERVO_PWM_PERIOD_US - 1U;
    htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_PWM_Init(&htim3) != HAL_OK) {
        Error_Handler();
    }
    pwm_channel_config(&htim3, TIM_CHANNEL_1);
    HAL_TIM_MspPostInit(&htim3);
}

static void MX_USART1_UART_Init(void)
{
    /* PA9 TX、PA10 RX；协议采用 115200 8-N-1，无硬件流控。 */
    huart1.Instance = USART1;
    huart1.Init.BaudRate = APP_UART_BAUD_RATE;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart1) != HAL_OK) {
        Error_Handler();
    }
}

static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_AFIO_CLK_ENABLE();

    /* 保留 SWD 的 PA13/PA14，只关闭 JTAG 以释放 PB3/PB4/PA15。 */
    __HAL_AFIO_REMAP_SWJ_NOJTAG();
    HAL_GPIO_WritePin(STATUS_LED_GPIO_Port, STATUS_LED_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET);

    gpio.Pin = STATUS_LED_Pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(STATUS_LED_GPIO_Port, &gpio);

    gpio.Pin = BUZZER_Pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(BUZZER_GPIO_Port, &gpio);

    /* PB12 内部上拉，实体辅助触点按下接 GND 产生下降沿。 */
    gpio.Pin = ESTOP_Pin;
    gpio.Mode = GPIO_MODE_IT_FALLING;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(ESTOP_GPIO_Port, &gpio);

    /* PB13 限位同样低有效，由 sensor 任务周期读取。 */
    gpio.Pin = LIMIT_Pin;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(LIMIT_GPIO_Port, &gpio);

    HAL_NVIC_SetPriority(EXTI15_10_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
}

void vApplicationTickHook(void)
{
    /* FreeRTOS SysTick 同时维护 HAL_GetTick，避免两个独立时基冲突。 */
    HAL_IncTick();
}

void vApplicationMallocFailedHook(void)
{
    Error_Handler();
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    Error_Handler();
}

void Error_Handler(void)
{
    /* 最保守的故障态：关闭中断和所有舵机 PWM，蜂鸣器持续报警。 */
    __disable_irq();
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 0);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, 0);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_3, 0);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_4, 0);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_SET);
    while (1) {
    }
}
