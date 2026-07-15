/**
 * @file sensors.c
 * @brief ADC 轮询采样和低有效限位读取。
 *
 * ADC1 不是扫描模式，因此每次读取前切换通道。PB0 是 FSR，PB1 是
 * 1:2 电源分压。缓存由 sensor 任务写，其他任务只读。
 */
#include "sensors.h"

#include "main.h"

static uint16_t pressure_raw;
static uint16_t voltage_mv = 6000;

static uint16_t read_channel(uint32_t channel)
{
    /* 55.5 周期采样时间兼顾 FSR/电阻分压的源阻抗和 20 ms 周期余量。 */
    ADC_ChannelConfTypeDef config = {0};
    config.Channel = channel;
    config.Rank = ADC_REGULAR_RANK_1;
    config.SamplingTime = ADC_SAMPLETIME_55CYCLES_5;
    if (HAL_ADC_ConfigChannel(&hadc1, &config) != HAL_OK) {
        return 0;
    }
    if (HAL_ADC_Start(&hadc1) != HAL_OK) {
        return 0;
    }
    if (HAL_ADC_PollForConversion(&hadc1, 2) != HAL_OK) {
        /* 超时后必须停止 ADC，防止下次通道配置处于未知状态。 */
        HAL_ADC_Stop(&hadc1);
        return 0;
    }
    const uint16_t value = (uint16_t)HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);
    return value;
}

void sensors_init(void)
{
    pressure_raw = 0;
}

void sensors_sample(void)
{
    pressure_raw = read_channel(ADC_CHANNEL_8);
    const uint32_t voltage_adc = read_channel(ADC_CHANNEL_9);
    /* 3.3 V ADC × 2 倍分压还原：raw * 3300 * 2 / 4095。 */
    voltage_mv = (uint16_t)((voltage_adc * 6600UL) / 4095UL);
}

uint16_t sensors_pressure_raw(void)
{
    return pressure_raw;
}

uint16_t sensors_voltage_mv(void)
{
    return voltage_mv;
}

bool sensors_limit_active(void)
{
    return HAL_GPIO_ReadPin(LIMIT_GPIO_Port, LIMIT_Pin) == GPIO_PIN_RESET;
}
