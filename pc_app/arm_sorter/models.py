"""上位机各模块共享的数据类型。

这里仅定义数据，不放业务逻辑，避免视觉、调度、串口和 GUI 之间形成
循环依赖。坐标统一使用毫米，角度统一使用度；只有协议打包时才转换成
整数和 0.1° 单位。
"""

from __future__ import annotations

from dataclasses import dataclass, field
from enum import Enum
from time import monotonic


class ObjectClass(str, Enum):
    """系统支持的三种分类标签；字符串值同时用于界面和日志。"""
    RED = "RED"
    BLUE = "BLUE"
    YELLOW = "YELLOW"


class ControlMode(str, Enum):
    """上位机控制模式，中文值直接显示在下拉框中。"""
    MANUAL = "手动"
    SEMI_AUTO = "半自动"
    AUTO = "全自动"


@dataclass(frozen=True)
class Detection:
    """一帧图像中的单个有效目标。

    ``pixel_x/pixel_y`` 是 640×480 图像坐标；``robot_x_mm/robot_y_mm``
    是经过 Homography 转换后的机械臂平面坐标。``frozen=True`` 防止目标
    入队后被视觉线程意外修改。
    """
    object_class: ObjectClass
    pixel_x: int
    pixel_y: int
    area: float
    bbox: tuple[int, int, int, int]
    robot_x_mm: float | None = None
    robot_y_mm: float | None = None

    @property
    def key(self) -> tuple[str, int, int]:
        """返回目标去重键。

        中心坐标按 20 像素网格量化，可吸收轮廓中心每帧几像素的抖动，
        避免同一物体被连续加入任务队列。若更换高分辨率相机，应同比例
        调整这里的 20。
        """
        return (self.object_class.value, round(self.pixel_x / 20), round(self.pixel_y / 20))


@dataclass
class PickTask:
    """等待发送给机械臂的抓取任务，坐标单位均为毫米。"""
    object_class: ObjectClass
    x_mm: float
    y_mm: float
    z_mm: float = 15.0
    source_key: tuple[str, int, int] | None = None
    attempts: int = 0
    created_at: float = field(default_factory=monotonic)


@dataclass
class RobotStatus:
    """上位机保存的最新机械臂状态镜像。

    实机模式由 STATUS 帧更新，仿真模式由 :class:`VirtualRobotLink` 更新。
    该对象由 GUI 定期读取，因此字段保持简单、可直接显示。
    """
    connected: bool = False
    busy: bool = False
    emergency_stop: bool = False
    pressure_raw: int = 0
    voltage_mv: int = 6000
    joint_angles_deg: tuple[float, float, float, float, float] = (90, 90, 90, 90, 20)
    completed_picks: int = 0
    failed_picks: int = 0
    last_error: str = ""
