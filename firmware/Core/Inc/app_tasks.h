#ifndef APP_TASKS_H
#define APP_TASKS_H

/** @file app_tasks.h @brief 创建四个项目 FreeRTOS 任务。 */

/** 创建 comm/control/sensor/telemetry；任一创建失败进入 Error_Handler。 */
void app_tasks_start(void);

#endif
