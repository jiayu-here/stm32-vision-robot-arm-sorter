#ifndef KINEMATICS_H
#define KINEMATICS_H

#include <stdbool.h>

/** @file kinematics.h @brief 4 自由度机械臂解析逆运动学接口。 */

/** 一次逆解的四个关节角结果，单位为度。 */
typedef struct {
    float base_deg;
    float shoulder_deg;
    float elbow_deg;
    float wrist_deg;
} ArmJointSolution;

/**
 * @brief 求目标点对应的底座、肩、肘、腕角。
 * @param x_mm 目标 x 坐标，单位 mm。
 * @param y_mm 目标 y 坐标，单位 mm。
 * @param z_mm 目标 z 坐标，单位 mm。
 * @param solution 成功时写入四个角度，不可为 NULL。
 * @return true 表示目标在工作空间内且存在 0..180° 的解析解。
 */
bool kinematics_solve(float x_mm, float y_mm, float z_mm, ArmJointSolution *solution);

/** @brief 仅检查目标是否落在 app_config.h 定义的长方体工作空间。 */
bool kinematics_in_workspace(float x_mm, float y_mm, float z_mm);

#endif
