"""真实 USB 摄像头和可重复的仿真摄像头。

两个类提供相同的 ``read/release`` 接口，因此 GUI 和视觉模块不需要知道
图像来自真实硬件还是合成场景。仿真对象在抓取成功后从场景中删除，用于
验证从识别到任务完成的闭环。
"""

from __future__ import annotations

from dataclasses import dataclass
from math import hypot
from threading import Lock

import cv2
import numpy as np

from .calibration import WorkspaceCalibration
from .models import ObjectClass


class OpenCVCamera:
    """使用 OpenCV DirectShow 后端读取 Windows USB 摄像头。"""
    def __init__(self, index: int, width: int = 640, height: int = 480) -> None:
        """打开指定编号相机并请求目标分辨率；打不开时立即报错。"""
        self.capture = cv2.VideoCapture(index, cv2.CAP_DSHOW)
        self.capture.set(cv2.CAP_PROP_FRAME_WIDTH, width)
        self.capture.set(cv2.CAP_PROP_FRAME_HEIGHT, height)
        if not self.capture.isOpened():
            raise RuntimeError(f"cannot open camera {index}")

    def read(self) -> tuple[bool, np.ndarray | None]:
        """读取一帧 BGR 图像，返回值与 ``cv2.VideoCapture.read`` 一致。"""
        return self.capture.read()

    def release(self) -> None:
        """释放 DirectShow 设备，使其他程序能重新打开摄像头。"""
        self.capture.release()


@dataclass
class SimulatedObject:
    """仿真工作区中的一个彩色几何目标。"""
    object_class: ObjectClass
    pixel_x: int
    pixel_y: int
    shape: str


class SyntheticCamera:
    """生成 640×480 固定场景，供无硬件演示和自动测试使用。"""
    def __init__(self, calibration: WorkspaceCalibration, width: int = 640, height: int = 480) -> None:
        """保存画布尺寸和标定对象，并创建初始目标列表。"""
        self.width = width
        self.height = height
        self.calibration = calibration
        self._lock = Lock()
        self._objects = self._initial_objects()

    @staticmethod
    def _initial_objects() -> list[SimulatedObject]:
        """返回每次复位时完全相同的四个目标，保证测试可重复。"""
        return [
            SimulatedObject(ObjectClass.RED, 185, 160, "square"),
            SimulatedObject(ObjectClass.BLUE, 325, 260, "circle"),
            SimulatedObject(ObjectClass.YELLOW, 465, 175, "triangle"),
            SimulatedObject(ObjectClass.RED, 430, 340, "circle"),
        ]

    def reset(self) -> None:
        """恢复初始四目标；锁保护 GUI 读取和回调删除不会冲突。"""
        with self._lock:
            self._objects = self._initial_objects()

    def read(self) -> tuple[bool, np.ndarray]:
        """绘制背景网格、工作区边框和当前仍存在的彩色目标。"""
        frame = np.full((self.height, self.width, 3), (47, 62, 58), dtype=np.uint8)
        cv2.rectangle(frame, (100, 80), (540, 400), (110, 110, 110), 2)
        for x in range(100, 541, 40):
            cv2.line(frame, (x, 80), (x, 400), (55, 75, 70), 1)
        for y in range(80, 401, 40):
            cv2.line(frame, (100, y), (540, y), (55, 75, 70), 1)
        with self._lock:
            objects = list(self._objects)
        colors = {ObjectClass.RED: (0, 0, 230), ObjectClass.BLUE: (230, 80, 20), ObjectClass.YELLOW: (0, 220, 245)}
        for item in objects:
            color = colors[item.object_class]
            center = (item.pixel_x, item.pixel_y)
            if item.shape == "circle":
                cv2.circle(frame, center, 24, color, -1)
            elif item.shape == "triangle":
                points = np.array([[item.pixel_x, item.pixel_y - 28], [item.pixel_x - 28, item.pixel_y + 24], [item.pixel_x + 28, item.pixel_y + 24]])
                cv2.fillPoly(frame, [points], color)
            else:
                cv2.rectangle(frame, (item.pixel_x - 24, item.pixel_y - 24), (item.pixel_x + 24, item.pixel_y + 24), color, -1)
        cv2.putText(frame, "SIMULATION WORKSPACE", (105, 65), cv2.FONT_HERSHEY_SIMPLEX, 0.65, (210, 220, 220), 2)
        return True, frame

    def remove_nearest(self, x_mm: float, y_mm: float, tolerance_mm: float = 35.0) -> bool:
        """模拟抓取：删除离命令坐标最近且误差不超过阈值的目标。

        返回 False 表示命令位置附近没有物体，虚拟机械臂据此上报失败。
        """
        with self._lock:
            if not self._objects:
                return False
            distances = []
            for item in self._objects:
                rx, ry = self.calibration.pixel_to_robot(item.pixel_x, item.pixel_y)
                distances.append(hypot(rx - x_mm, ry - y_mm))
            index = int(np.argmin(distances))
            if distances[index] > tolerance_mm:
                return False
            self._objects.pop(index)
            return True

    def release(self) -> None:
        """与真实相机接口对齐；仿真没有需要释放的设备。"""
        return
