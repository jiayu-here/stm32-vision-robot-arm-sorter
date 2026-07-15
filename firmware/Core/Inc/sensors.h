#ifndef SENSORS_H
#define SENSORS_H

#include <stdbool.h>
#include <stdint.h>

/** @file sensors.h @brief FSR、电源电压和限位开关采样接口。 */

/** 初始化软件缓存；ADC 外设本身由 main.c 初始化。 */
void sensors_init(void);
/** 依次采样 ADC8 压力和 ADC9 电压，应由 20 ms 传感器任务调用。 */
void sensors_sample(void);
/** 返回最近一次 FSR ADC 原始值 0..4095。 */
uint16_t sensors_pressure_raw(void);
/** 返回按 1:2 分压换算的舵机电源电压，单位 mV。 */
uint16_t sensors_voltage_mv(void);
/** PB13 为低电平时返回 true。 */
bool sensors_limit_active(void);

#endif
