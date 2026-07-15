"""常见 4 自由度桌面机械臂的解析正/逆运动学。

模型使用底座旋转 + 肩肘二维两连杆，腕关节保持中位。这里既给上位机
做发送前可达性检查，也提供正解用于自动测试。真实机械臂的舵机零偏、
回差和安装方向仍需实机标定。
"""

from __future__ import annotations

from dataclasses import dataclass
from math import acos, atan2, cos, degrees, hypot, radians, sin


@dataclass(frozen=True)
class ArmGeometry:
    """机械尺寸，单位 mm；长度测量的是各旋转轴中心距。"""
    base_height_mm: float = 65.0
    upper_arm_mm: float = 105.0
    forearm_mm: float = 105.0
    tool_offset_mm: float = 55.0


class UnreachableTarget(ValueError):
    """目标超出几何可达域或需要关节角越界。"""
    pass


def inverse_kinematics(
    x_mm: float, y_mm: float, z_mm: float, geometry: ArmGeometry = ArmGeometry()
) -> tuple[float, float, float, float]:
    """由目标 ``(x,y,z) mm`` 求底座、肩、肘、腕角度。

    算法先用 ``atan2`` 求底座角，再把问题投影到机械臂竖直平面。
    工具水平偏移从平面半径中扣除，肩/肘使用余弦定理求解。当前选择
    “肘下”解析分支，腕保持 90°；如机械结构不同，需要重新选择分支。
    """
    base = degrees(atan2(y_mm, x_mm)) + 90.0
    # hypot 保留 x/y 方向信息给底座后，只留下肩肘平面的径向距离。
    radial = hypot(x_mm, y_mm) - geometry.tool_offset_mm
    vertical = z_mm - geometry.base_height_mm
    reach_sq = radial * radial + vertical * vertical
    l1, l2 = geometry.upper_arm_mm, geometry.forearm_mm
    cosine_elbow = (reach_sq - l1 * l1 - l2 * l2) / (2 * l1 * l2)
    if not -1.0 <= cosine_elbow <= 1.0:
        # acos 的输入超出 [-1,1] 表示两连杆无几何交点。
        raise UnreachableTarget(f"target ({x_mm:.1f}, {y_mm:.1f}, {z_mm:.1f}) mm is unreachable")
    elbow_internal = acos(max(-1.0, min(1.0, cosine_elbow)))
    shoulder_math = atan2(vertical, radial) - atan2(l2 * sin(elbow_internal), l1 + l2 * cos(elbow_internal))
    shoulder = degrees(shoulder_math) + 90.0
    elbow = 180.0 - degrees(elbow_internal)
    # The common acrylic 4-DOF arm is used with a neutral wrist for the
    # baseline build. Real servo offsets are calibrated after assembly.
    wrist = 90.0
    result = (base, shoulder, elbow, wrist)
    if any(not 0 <= angle <= 180 for angle in result):
        raise UnreachableTarget(f"target requires out-of-range joint angles: {result}")
    return result


def forward_kinematics(
    base_deg: float, shoulder_deg: float, elbow_deg: float, geometry: ArmGeometry = ArmGeometry()
) -> tuple[float, float, float]:
    """由底座、肩、肘角反算末端位置，用于验证逆解和测量误差。"""
    base = radians(base_deg - 90.0)
    shoulder = radians(shoulder_deg - 90.0)
    elbow_internal = radians(180.0 - elbow_deg)
    radial = (
        geometry.upper_arm_mm * cos(shoulder)
        + geometry.forearm_mm * cos(shoulder + elbow_internal)
        + geometry.tool_offset_mm
    )
    z_mm = geometry.base_height_mm + geometry.upper_arm_mm * sin(shoulder) + geometry.forearm_mm * sin(
        shoulder + elbow_internal
    )
    return radial * cos(base), radial * sin(base), z_mm
