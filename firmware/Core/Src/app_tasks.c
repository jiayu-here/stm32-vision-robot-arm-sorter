/**
 * @file app_tasks.c
 * @brief 项目四个 FreeRTOS 周期任务及优先级安排。
 *
 * 优先级从高到低：20 ms 控制(4)、通信解析(3)、传感器(2)、遥测(1)。
 * 所有任务都用短周期非阻塞循环，不在控制任务中做 UART 阻塞接收。
 */
#include "app_tasks.h"

#include "FreeRTOS.h"
#include "app_config.h"
#include "main.h"
#include "protocol.h"
#include "robot_control.h"
#include "sensors.h"
#include "task.h"

static void communication_task(void *argument)
{
    (void)argument;
    for (;;) {
        /* ISR 只收字节；完整帧验证和命令执行放在任务上下文。 */
        protocol_process();
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

static void control_task(void *argument)
{
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();
    for (;;) {
        const uint32_t now_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        /* 机械臂忙时必须持续收到上位机 1 s 心跳；3 s 无合法帧则急停。 */
        if (robot_is_busy() && (uint32_t)(now_ms - protocol_last_valid_rx_ms()) > APP_COMM_TIMEOUT_MS) {
            robot_emergency_stop();
        }
        robot_update_20ms();
        /* DelayUntil 以固定节拍运行，避免任务执行时间造成周期累积漂移。 */
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(20));
    }
}

static void sensor_task(void *argument)
{
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();
    for (;;) {
        sensors_sample();
        /* 限位是低有效硬安全输入，任何状态下触发都锁存急停。 */
        if (sensors_limit_active()) {
            robot_emergency_stop();
        }
#if APP_ENABLE_VOLTAGE_MONITOR
        /* 未连接 PB1 分压时 ADC 读 0，所以该功能默认编译关闭。 */
        if (sensors_voltage_mv() < APP_LOW_VOLTAGE_MV) {
            robot_emergency_stop();
        }
#endif
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(20));
    }
}

static void telemetry_task(void *argument)
{
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();
    for (;;) {
        /* 200 ms 状态帧供 GUI 显示；LED 翻转用于判断调度器仍在运行。 */
        protocol_send_status();
        HAL_GPIO_TogglePin(STATUS_LED_GPIO_Port, STATUS_LED_Pin);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(200));
    }
}

void app_tasks_start(void)
{
    /* 栈深单位是 StackType_t（Cortex-M3 上为 4 字节），不是字节。 */
    BaseType_t result = pdPASS;
    result &= xTaskCreate(communication_task, "comm", 192, NULL, 3, NULL);
    result &= xTaskCreate(control_task, "control", 192, NULL, 4, NULL);
    result &= xTaskCreate(sensor_task, "sensor", 128, NULL, 2, NULL);
    result &= xTaskCreate(telemetry_task, "telemetry", 160, NULL, 1, NULL);
    if (result != pdPASS) {
        Error_Handler();
    }
}
