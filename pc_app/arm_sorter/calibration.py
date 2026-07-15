"""摄像头像素坐标到机械臂平面坐标的四点标定。

使用 3×3 Homography 可以补偿俯视相机的平移、缩放、旋转和轻微透视。
它只描述固定桌面平面，不提供深度；抓取高度 z 由任务配置给出。
"""

from __future__ import annotations

from dataclasses import dataclass
import json
from pathlib import Path

import cv2
import numpy as np


# 四点顺序必须一致：左上、右上、右下、左下。默认值只用于仿真。
DEFAULT_PIXEL_POINTS = np.float32([[100, 80], [540, 80], [540, 400], [100, 400]])
DEFAULT_ROBOT_POINTS = np.float32([[100, -150], [260, -150], [260, 150], [100, 150]])


@dataclass
class WorkspaceCalibration:
    """封装像素→机械臂坐标的 3×3 单应矩阵。"""
    matrix: np.ndarray

    @classmethod
    def default(cls) -> "WorkspaceCalibration":
        """构造与仿真工作区一致的默认矩阵。"""
        matrix, _ = cv2.findHomography(DEFAULT_PIXEL_POINTS, DEFAULT_ROBOT_POINTS)
        return cls(matrix)

    @classmethod
    def from_points(
        cls, pixel_points: list[tuple[float, float]], robot_points: list[tuple[float, float]]
    ) -> "WorkspaceCalibration":
        """由至少四对对应点估计 Homography。

        RANSAC 可在点数多于四个时忽略少量误点；四点模式下仍要求点不
        共线、顺序与实际坐标一致。
        """
        if len(pixel_points) < 4 or len(pixel_points) != len(robot_points):
            raise ValueError("at least four matching calibration points are required")
        matrix, mask = cv2.findHomography(np.float32(pixel_points), np.float32(robot_points), cv2.RANSAC)
        if matrix is None or mask is None:
            raise ValueError("calibration points are degenerate")
        return cls(matrix)

    def pixel_to_robot(self, pixel_x: float, pixel_y: float) -> tuple[float, float]:
        """把单个像素中心转换为机械臂平面毫米坐标。"""
        source = np.float32([[[pixel_x, pixel_y]]])
        result = cv2.perspectiveTransform(source, self.matrix)[0, 0]
        return float(result[0]), float(result[1])

    def save(self, path: Path) -> None:
        """以可读 JSON 保存矩阵，方便备份和人工审阅。"""
        path.write_text(json.dumps({"homography": self.matrix.tolist()}, indent=2), encoding="utf-8")

    @classmethod
    def load(cls, path: Path) -> "WorkspaceCalibration":
        """读取矩阵，并拒绝非 3×3 的损坏配置。"""
        data = json.loads(path.read_text(encoding="utf-8"))
        matrix = np.asarray(data["homography"], dtype=np.float64)
        if matrix.shape != (3, 3):
            raise ValueError("homography must be a 3x3 matrix")
        return cls(matrix)
