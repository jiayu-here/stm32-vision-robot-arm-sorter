"""连接视觉、任务队列和机械臂链路的上位机控制器。

控制器不直接操作 Tkinter，也不直接读串口。GUI 每帧调用 ``update``，
控制器根据当前模式入队、处理固件事件，并保证同一时间最多发送一个任务。
这种分层使仿真链路和真实串口链路能复用相同控制逻辑。
"""

from __future__ import annotations

from collections.abc import Callable

from .kinematics import UnreachableTarget, inverse_kinematics
from .links import LinkEvent, RobotLink
from .models import ControlMode, Detection, PickTask
from .scheduler import TaskScheduler


class SortingController:
    """上位机分拣状态协调器。"""
    def __init__(self, link: RobotLink, logger: Callable[[str], None] | None = None) -> None:
        """绑定一个仿真/串口链路，并创建空任务队列。"""
        self.link = link
        self.scheduler = TaskScheduler()
        self.mode = ControlMode.AUTO
        self.running = False
        self.current_task: PickTask | None = None
        self.log = logger or (lambda message: None)

    def set_mode(self, mode: ControlMode) -> None:
        """切换模式，同时暂停并清空旧模式遗留任务。"""
        self.mode = mode
        self.running = False
        self.scheduler.clear()
        self.log(f"已切换到{mode.value}模式")

    def set_running(self, running: bool) -> None:
        """开始或暂停自动发送；暂停不会强行中断固件当前动作。"""
        self.running = running
        self.log("自动分拣已启动" if running else "自动分拣已暂停")

    def update(self, detections: list[Detection]) -> None:
        """执行一次非阻塞控制循环，预期由 GUI 每 50 ms 调用。

        顺序很重要：先推进链路并处理完成事件，再同步目标可见性，最后才
        根据模式入队和派发，避免旧帧把刚抓走的物体重新加入队列。
        """
        self.link.tick()
        self._handle_events(self.link.poll_events())
        self.scheduler.sync_visible(detections)
        if self.mode == ControlMode.AUTO and self.running:
            for detection in detections:
                self.scheduler.add_detection(detection)
        if self.running and self.current_task is None and not self.link.status.busy:
            task = self.scheduler.pop()
            if task is not None:
                self._dispatch(task)

    def queue_detection(self, detection: Detection) -> bool:
        """半自动模式使用：把用户点击的检测目标加入队列。"""
        added = self.scheduler.add_detection(detection)
        if added:
            self.log(f"任务入队：{detection.object_class.value} @ ({detection.robot_x_mm:.0f}, {detection.robot_y_mm:.0f}) mm")
        return added

    def queue_manual(self, task: PickTask) -> bool:
        """加入外部构造的坐标任务，主要用于扩展和测试。"""
        return self.scheduler.add_manual(task)

    def _dispatch(self, task: PickTask) -> None:
        """做上位机可达性预检查，然后向链路发送 PICK。

        固件仍会独立检查一次；上位机检查用于尽早给用户可读错误，不能替代
        MCU 端安全边界。
        """
        try:
            inverse_kinematics(task.x_mm, task.y_mm, task.z_mm)
            self.link.send_pick(task)
            self.current_task = task
            self.log(f"开始抓取 {task.object_class.value}：({task.x_mm:.0f}, {task.y_mm:.0f}, {task.z_mm:.0f}) mm")
        except (UnreachableTarget, RuntimeError, ValueError) as error:
            self.scheduler.complete(task)
            self.log(f"任务拒绝：{error}")

    def _handle_events(self, events: list[LinkEvent]) -> None:
        """把链路事件写日志，并在最终成功/失败时释放当前任务。"""
        for event in events:
            self.log(event.detail)
            if event.kind in {"pick_success", "pick_failed"} and self.current_task is not None:
                self.scheduler.complete(self.current_task)
                self.current_task = None
