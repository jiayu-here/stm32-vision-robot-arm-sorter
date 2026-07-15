"""抓取任务去重、排队和最近目标优先调度。"""

from __future__ import annotations

from collections import deque
from math import hypot

from .models import Detection, PickTask


class TaskScheduler:
    """容量有限的任务队列，并维护当前画面目标的去重键。"""
    def __init__(self, max_tasks: int = 20) -> None:
        """创建空队列；``max_tasks`` 防止静止画面异常导致无限增长。"""
        self._queue: deque[PickTask] = deque()
        self._known_keys: set[tuple[str, int, int]] = set()
        self.max_tasks = max_tasks

    def add_detection(self, detection: Detection) -> bool:
        """把视觉目标转成任务；缺少坐标、重复或队列满时返回 False。"""
        if detection.robot_x_mm is None or detection.robot_y_mm is None or detection.key in self._known_keys:
            return False
        if len(self._queue) >= self.max_tasks:
            return False
        task = PickTask(
            detection.object_class,
            detection.robot_x_mm,
            detection.robot_y_mm,
            source_key=detection.key,
        )
        self._known_keys.add(detection.key)
        self._queue.append(task)
        self._sort_nearest_first()
        return True

    def add_manual(self, task: PickTask) -> bool:
        """加入由用户或测试代码构造的任务，不使用视觉去重键。"""
        if len(self._queue) >= self.max_tasks:
            return False
        self._queue.append(task)
        self._sort_nearest_first()
        return True

    def pop(self) -> PickTask | None:
        """取出下一个任务；空队列返回 None。"""
        return self._queue.popleft() if self._queue else None

    def complete(self, task: PickTask) -> None:
        """标记当前任务结束。

        去重键不能在收到成功事件时立刻删除，因为 GUI 传给控制器的仍可能
        是抓取前一帧；必须等视觉确认目标消失后由 ``sync_visible`` 释放。
        """
        # Keep the key until vision confirms that the object disappeared.
        # This prevents one stale camera frame from immediately re-queuing it.
        return

    def sync_visible(self, detections: list[Detection]) -> None:
        """释放已经不在画面、也不在队列中的去重键。"""
        visible = {detection.key for detection in detections}
        queued = {task.source_key for task in self._queue if task.source_key is not None}
        self._known_keys.intersection_update(visible | queued)

    def clear(self) -> None:
        """清空等待任务和去重状态，用于切模式和急停。"""
        self._queue.clear()
        self._known_keys.clear()

    def snapshot(self) -> list[PickTask]:
        """返回队列副本，调用者不能直接修改内部 deque。"""
        return list(self._queue)

    def _sort_nearest_first(self) -> None:
        """按目标到基座平面原点的欧氏距离从近到远排序。"""
        self._queue = deque(sorted(self._queue, key=lambda task: hypot(task.x_mm, task.y_mm)))

    def __len__(self) -> int:
        """返回当前等待任务数，不包含正在执行的任务。"""
        return len(self._queue)
