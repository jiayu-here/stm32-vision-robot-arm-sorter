"""基于 HSV 阈值和轮廓的红、蓝、黄目标检测。

处理流水线：BGR→HSV、按类别生成掩膜、开运算去小噪点、闭运算补洞、
面积筛选、矩计算中心、Homography 转毫米坐标。固定颜色场景下该方案比
需要训练数据的通用检测模型更稳定、可解释且延迟更低。
"""

from __future__ import annotations

from dataclasses import dataclass

import cv2
import numpy as np

from .calibration import WorkspaceCalibration
from .models import Detection, ObjectClass


@dataclass(frozen=True)
class HsvRange:
    """OpenCV HSV 的闭区间；H 范围 0–179，S/V 范围 0–255。"""
    lower: tuple[int, int, int]
    upper: tuple[int, int, int]


# 红色跨越 H=0，因此使用两个区间；调灯光时先改 S/V 下限。
HSV_RANGES: dict[ObjectClass, tuple[HsvRange, ...]] = {
    ObjectClass.RED: (HsvRange((0, 100, 80), (10, 255, 255)), HsvRange((170, 100, 80), (179, 255, 255))),
    ObjectClass.BLUE: (HsvRange((95, 90, 70), (130, 255, 255)),),
    ObjectClass.YELLOW: (HsvRange((18, 100, 100), (38, 255, 255)),),
}

DRAW_COLORS = {ObjectClass.RED: (0, 0, 255), ObjectClass.BLUE: (255, 0, 0), ObjectClass.YELLOW: (0, 220, 255)}


class ColorDetector:
    """执行颜色检测并把结果映射到机械臂坐标。"""
    def __init__(self, calibration: WorkspaceCalibration, minimum_area: float = 500.0) -> None:
        """创建检测器；小于 ``minimum_area`` 像素的轮廓会被忽略。"""
        self.calibration = calibration
        self.minimum_area = minimum_area
        self.kernel = np.ones((5, 5), np.uint8)

    def detect(self, frame: np.ndarray) -> list[Detection]:
        """检测一帧 BGR 图像，返回按轮廓面积从大到小排列的目标。"""
        hsv = cv2.cvtColor(frame, cv2.COLOR_BGR2HSV)
        detections: list[Detection] = []
        for object_class, ranges in HSV_RANGES.items():
            mask = np.zeros(hsv.shape[:2], dtype=np.uint8)
            for hsv_range in ranges:
                # 同一类别可有多段色相范围，掩膜用按位或合并。
                mask |= cv2.inRange(hsv, np.array(hsv_range.lower), np.array(hsv_range.upper))
            # 先开后闭：去除孤立像素，再填补目标内部的小空洞。
            mask = cv2.morphologyEx(mask, cv2.MORPH_OPEN, self.kernel)
            mask = cv2.morphologyEx(mask, cv2.MORPH_CLOSE, self.kernel)
            contours, _ = cv2.findContours(mask, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
            for contour in contours:
                area = cv2.contourArea(contour)
                if area < self.minimum_area:
                    continue
                x, y, w, h = cv2.boundingRect(contour)
                moments = cv2.moments(contour)
                if moments["m00"] == 0:
                    continue
                center_x = round(moments["m10"] / moments["m00"])
                center_y = round(moments["m01"] / moments["m00"])
                robot_x, robot_y = self.calibration.pixel_to_robot(center_x, center_y)
                detections.append(
                    Detection(object_class, center_x, center_y, area, (x, y, w, h), robot_x, robot_y)
                )
        return sorted(detections, key=lambda item: item.area, reverse=True)

    @staticmethod
    def annotate(frame: np.ndarray, detections: list[Detection]) -> np.ndarray:
        """在副本上绘制框、中心点、类别和毫米坐标，不修改原图。"""
        output = frame.copy()
        for detection in detections:
            x, y, w, h = detection.bbox
            color = DRAW_COLORS[detection.object_class]
            cv2.rectangle(output, (x, y), (x + w, y + h), color, 2)
            cv2.circle(output, (detection.pixel_x, detection.pixel_y), 4, (255, 255, 255), -1)
            label = f"{detection.object_class.value} ({detection.robot_x_mm:.0f}, {detection.robot_y_mm:.0f})mm"
            cv2.putText(output, label, (x, max(20, y - 8)), cv2.FONT_HERSHEY_SIMPLEX, 0.5, color, 2)
        return output
