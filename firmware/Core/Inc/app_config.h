#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/**
 * @file app_config.h
 * @brief 项目需要人工标定或按硬件修改的集中配置。
 *
 * 修改本文件后必须重新编译并烧录。机械尺寸还要同步修改上位机
 * pc_app/arm_sorter/kinematics.py，协议参数必须与 Python 端保持一致。
 */

/* ----------------------------- 通信与安全 ----------------------------- */
/** 上下位机协议版本；不一致的帧会返回错误码 0x01。 */
#define APP_PROTOCOL_VERSION       1U
/** USART1 波特率。main.c 初始化和上位机 SerialRobotLink 必须一致。 */
#define APP_UART_BAUD_RATE         115200U
/** FSR ADC 原始值达到该阈值才认为夹持成功，范围 0..4095。 */
#define APP_PRESSURE_THRESHOLD     1800U
/** 首次夹取失败后允许的小偏移重试次数。 */
#define APP_MAX_PICK_RETRIES       2U
/** 0：不检查 PB1 电压；1：低于 APP_LOW_VOLTAGE_MV 时急停。 */
#define APP_ENABLE_VOLTAGE_MONITOR 0U
/** 舵机电源低压阈值，单位 mV；启用前必须校准 1:2 分压。 */
#define APP_LOW_VOLTAGE_MV         4500U
/** 机械臂忙碌时合法串口帧的最大间隔，超时触发急停。 */
#define APP_COMM_TIMEOUT_MS        3000U

/* ----------------------------- 机械臂几何 ----------------------------- */
/** 桌面到肩关节旋转轴中心的高度，单位 mm。 */
#define ARM_BASE_HEIGHT_MM  65.0f
/** 肩轴到肘轴中心距，单位 mm。 */
#define ARM_UPPER_ARM_MM    105.0f
/** 肘轴到腕轴中心距，单位 mm。 */
#define ARM_FOREARM_MM      105.0f
/** 腕轴到夹取中心的水平偏移，单位 mm。 */
#define ARM_TOOL_OFFSET_MM  55.0f

/* 工作空间是软件安全边界，应小于机械结构的理论最大范围。 */
#define ARM_X_MIN_MM   80.0f
#define ARM_X_MAX_MM   270.0f
#define ARM_Y_MIN_MM  -160.0f
#define ARM_Y_MAX_MM   160.0f
#define ARM_Z_MIN_MM    0.0f
#define ARM_Z_MAX_MM   100.0f
#define ARM_SAFE_Z_MM   80.0f

/* ------------------------------ 分类箱坐标 ---------------------------- */
/** 红、蓝、黄分类箱的夹爪落点，均为机械臂坐标系下的 mm。 */
#define BIN_RED_X_MM      100.0f
#define BIN_RED_Y_MM     -140.0f
#define BIN_RED_Z_MM       35.0f
#define BIN_BLUE_X_MM     180.0f
#define BIN_BLUE_Y_MM    -140.0f
#define BIN_BLUE_Z_MM      35.0f
#define BIN_YELLOW_X_MM   260.0f
#define BIN_YELLOW_Y_MM  -140.0f
#define BIN_YELLOW_Z_MM    35.0f

/* ------------------------------- 舵机 -------------------------------- */
/** 通道顺序：0 底座、1 肩、2 肘、3 腕、4 夹爪。 */
#define SERVO_COUNT            5U
/** 标准模拟舵机周期 20 ms，即 50 Hz。 */
#define SERVO_PWM_PERIOD_US    20000U
/** 0° 和 180° 的脉宽；必须按实际舵机规格收紧。 */
#define SERVO_MIN_PULSE_US     500U
#define SERVO_MAX_PULSE_US     2500U
/** control 任务每 20 ms 允许的最大角度变化，2° 对应约 100°/s。 */
#define SERVO_MAX_STEP_DEG     2.0f
/** 夹爪张开/闭合角；闭合角必须避免舵机长期堵转。 */
#define GRIPPER_OPEN_DEG       20.0f
#define GRIPPER_CLOSED_DEG     115.0f

#endif
