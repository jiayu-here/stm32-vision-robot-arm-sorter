/**
 * @file kinematics.c
 * @brief 底座旋转 + 肩肘两连杆的解析逆运动学。
 *
 * 输入坐标以底座在桌面的投影为原点，z=0 为桌面。函数先检查保守
 * 工作空间，再求几何解和 0..180° 舵机范围。腕关节保持 90° 中位。
 */
#include "kinematics.h"

#include "app_config.h"
#include <math.h>
#include <stddef.h>

#define RAD_TO_DEG 57.2957795131f

bool kinematics_in_workspace(float x_mm, float y_mm, float z_mm)
{
    /* 软件长方体边界比理论球形可达域更直观，也便于避开基座自撞区。 */
    return x_mm >= ARM_X_MIN_MM && x_mm <= ARM_X_MAX_MM &&
           y_mm >= ARM_Y_MIN_MM && y_mm <= ARM_Y_MAX_MM &&
           z_mm >= ARM_Z_MIN_MM && z_mm <= ARM_Z_MAX_MM;
}

bool kinematics_solve(float x_mm, float y_mm, float z_mm, ArmJointSolution *solution)
{
    if (solution == NULL || !kinematics_in_workspace(x_mm, y_mm, z_mm)) {
        return false;
    }

    /* atan2 保留象限；+90° 把数学 0° 映射到舵机安装中位。 */
    const float base = atan2f(y_mm, x_mm) * RAD_TO_DEG + 90.0f;
    /* 肩肘只处理竖直平面，先扣除腕到夹爪中心的水平工具偏移。 */
    const float radial = sqrtf(x_mm * x_mm + y_mm * y_mm) - ARM_TOOL_OFFSET_MM;
    const float vertical = z_mm - ARM_BASE_HEIGHT_MM;
    const float reach_sq = radial * radial + vertical * vertical;
    /* 余弦定理；结果超出 [-1,1] 表示两连杆圆没有交点。 */
    float cosine_elbow = (reach_sq - ARM_UPPER_ARM_MM * ARM_UPPER_ARM_MM - ARM_FOREARM_MM * ARM_FOREARM_MM) /
                         (2.0f * ARM_UPPER_ARM_MM * ARM_FOREARM_MM);
    if (cosine_elbow < -1.0f || cosine_elbow > 1.0f) {
        return false;
    }
    cosine_elbow = fmaxf(-1.0f, fminf(1.0f, cosine_elbow));
    const float elbow_internal = acosf(cosine_elbow);
    /* 选择与 Python 端一致的“肘下”解析分支。 */
    const float shoulder_math = atan2f(vertical, radial) -
        atan2f(ARM_FOREARM_MM * sinf(elbow_internal), ARM_UPPER_ARM_MM + ARM_FOREARM_MM * cosf(elbow_internal));
    const float shoulder = shoulder_math * RAD_TO_DEG + 90.0f;
    const float elbow = 180.0f - elbow_internal * RAD_TO_DEG;
    /* 常见 4DOF 套件先固定腕中位；装机后可按末端姿态扩展补偿公式。 */
    const float wrist = 90.0f;

    if (base < 0.0f || base > 180.0f || shoulder < 0.0f || shoulder > 180.0f || elbow < 0.0f || elbow > 180.0f) {
        return false;
    }
    solution->base_deg = base;
    solution->shoulder_deg = shoulder;
    solution->elbow_deg = elbow;
    solution->wrist_deg = wrist;
    return true;
}
