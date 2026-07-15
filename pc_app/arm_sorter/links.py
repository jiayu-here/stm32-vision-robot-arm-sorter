"""机械臂通信链路抽象、仿真实现和真实串口实现。

``RobotLink`` 规定控制器需要的最小接口。``VirtualRobotLink`` 用定时器
模拟动作完成，``SerialRobotLink`` 用后台线程接收 STM32 帧。两种实现
共享同一个 ``RobotStatus``，所以 GUI 不需要按模式写两套逻辑。
"""

from __future__ import annotations

from dataclasses import dataclass
from queue import Empty, Queue
import struct
from threading import Event, Lock, Thread
from time import monotonic, sleep
from typing import Callable

import serial
from serial.tools import list_ports

from .models import ObjectClass, PickTask, RobotStatus
from .protocol import Frame, FrameParser, MessageType, make_joint_payload, make_pick_payload, parse_status_payload


CLASS_IDS = {ObjectClass.RED: 1, ObjectClass.BLUE: 2, ObjectClass.YELLOW: 3}


@dataclass(frozen=True)
class LinkEvent:
    """链路向控制器上报的离散事件；kind 决定是否结束当前任务。"""
    kind: str
    detail: str = ""


class RobotLink:
    """控制器依赖的链路接口；具体实现必须保持所有方法非长时间阻塞。"""
    status: RobotStatus

    def tick(self) -> None:
        """推进链路定时行为；GUI 控制循环会周期调用。"""
        raise NotImplementedError

    def poll_events(self) -> list[LinkEvent]:
        """取走当前所有待处理事件。"""
        raise NotImplementedError

    def send_pick(self, task: PickTask) -> None:
        """发送一个坐标抓取任务。"""
        raise NotImplementedError

    def send_joints(self, angles: tuple[float, float, float, float, float]) -> None:
        """发送五个手动关节角。"""
        raise NotImplementedError

    def home(self) -> None:
        """请求回到固件定义的安全初始姿态。"""
        raise NotImplementedError

    def emergency_stop(self) -> None:
        """触发软件急停。"""
        raise NotImplementedError

    def clear_stop(self) -> None:
        """解除软件急停；调用后仍应显式回零。"""
        raise NotImplementedError

    def close(self) -> None:
        """释放串口、线程或其他链路资源。"""
        raise NotImplementedError


class VirtualRobotLink(RobotLink):
    """无需硬件的确定性机械臂模型，用于 GUI 演示和自动测试。"""
    def __init__(self, on_pick_success: Callable[[float, float], bool] | None = None, duration_s: float = 1.2) -> None:
        """设置抓取成功回调和每个虚拟动作的持续时间。"""
        self.status = RobotStatus(connected=True)
        self._events: Queue[LinkEvent] = Queue()
        self._finish_at = 0.0
        self._current_task: PickTask | None = None
        self._on_pick_success = on_pick_success
        self.duration_s = duration_s

    def tick(self) -> None:
        """达到模拟完成时间后删除场景目标并生成成功/失败事件。"""
        if not self.status.busy or monotonic() < self._finish_at:
            return
        task = self._current_task
        self.status.busy = False
        self.status.pressure_raw = 2300
        if task is not None and (self._on_pick_success is None or self._on_pick_success(task.x_mm, task.y_mm)):
            self.status.completed_picks += 1
            self._events.put(LinkEvent("pick_success", f"{task.object_class.value} 分拣完成"))
        else:
            self.status.failed_picks += 1
            self._events.put(LinkEvent("pick_failed", "模拟目标已不存在"))
        self._current_task = None

    def poll_events(self) -> list[LinkEvent]:
        """非阻塞清空线程安全队列。"""
        events: list[LinkEvent] = []
        while True:
            try:
                events.append(self._events.get_nowait())
            except Empty:
                return events

    def send_pick(self, task: PickTask) -> None:
        """开始一个定时任务；急停或忙碌时与固件一样拒绝。"""
        if self.status.emergency_stop:
            raise RuntimeError("急停未解除")
        if self.status.busy:
            raise RuntimeError("机械臂忙")
        self._current_task = task
        self.status.busy = True
        self.status.pressure_raw = 0
        self._finish_at = monotonic() + self.duration_s

    def send_joints(self, angles: tuple[float, float, float, float, float]) -> None:
        """仿真中直接更新角度；实机的渐变运动由固件完成。"""
        if self.status.emergency_stop:
            raise RuntimeError("急停未解除")
        self.status.joint_angles_deg = angles
        self._events.put(LinkEvent("info", "手动关节角已更新"))

    def home(self) -> None:
        """把仿真关节恢复为中位和夹爪张开角。"""
        if not self.status.emergency_stop:
            self.status.joint_angles_deg = (90, 90, 90, 90, 20)
            self._events.put(LinkEvent("info", "机械臂已回零"))

    def emergency_stop(self) -> None:
        """立即终止当前虚拟任务，并保留急停锁存状态。"""
        self.status.emergency_stop = True
        self.status.busy = False
        self._current_task = None
        self._events.put(LinkEvent("error", "急停已触发"))

    def clear_stop(self) -> None:
        """清除虚拟急停锁存并提示用户回零。"""
        self.status.emergency_stop = False
        self._events.put(LinkEvent("info", "急停已解除，请先回零"))

    def close(self) -> None:
        """把仿真连接状态标为离线。"""
        self.status.connected = False


class SerialRobotLink(RobotLink):
    """基于 pyserial 的 STM32 实机链路。

    主线程只负责发送和读取事件；守护线程持续接收字节并交给增量解析器。
    写操作由锁串行化，防止 GUI 命令和心跳同时写串口时帧字节交叉。
    """
    def __init__(self, port: str, baud_rate: int = 115200, timeout: float = 0.05) -> None:
        """打开串口、启动接收线程并发送 HELLO。失败时 pyserial 直接报错。"""
        self.status = RobotStatus()
        self._port = serial.Serial(port, baud_rate, timeout=timeout, write_timeout=0.2)
        self.status.connected = True
        self._parser = FrameParser()
        self._events: Queue[LinkEvent] = Queue()
        self._stop = Event()
        self._write_lock = Lock()
        self._sequence = 0
        self._pending: dict[int, MessageType] = {}
        self._last_query = 0.0
        self._thread = Thread(target=self._reader, name="robot-serial-reader", daemon=True)
        self._thread.start()
        self._send(MessageType.HELLO)

    @staticmethod
    def available_ports() -> list[str]:
        """返回 Windows 当前枚举到的 COM 端口名称。"""
        return [port.device for port in list_ports.comports()]

    def _next_sequence(self) -> int:
        """生成 0–255 循环序号，用于把 ACK 对应回原命令。"""
        self._sequence = (self._sequence + 1) & 0xFF
        return self._sequence

    def _send(self, message_type: MessageType, payload: bytes = b"") -> None:
        """编码并原子写出一帧，同时记录等待 ACK 的命令。"""
        sequence = self._next_sequence()
        frame = Frame(message_type, sequence, payload).encode()
        with self._write_lock:
            self._port.write(frame)
        self._pending[sequence] = message_type

    def _reader(self) -> None:
        """后台接收循环；串口异常转换为用户可见事件。"""
        try:
            while not self._stop.is_set():
                data = self._port.read(self._port.in_waiting or 1)
                for frame in self._parser.feed(data):
                    self._handle_frame(frame)
        except (serial.SerialException, OSError) as error:
            self.status.connected = False
            self._events.put(LinkEvent("error", f"串口断开：{error}"))

    def _handle_frame(self, frame: Frame) -> None:
        """按消息类型更新状态或生成控制事件。

        STATUS 是周期快照；EVENT 表示抓取最终结果或重试；ACK 的 result
        非 0 表示固件因 busy、急停、长度错误或不可达拒绝命令。
        """
        if frame.message_type == MessageType.STATUS:
            try:
                values = parse_status_payload(frame.payload)
                for key, value in values.items():
                    setattr(self.status, key, value)
            except ValueError as error:
                self._events.put(LinkEvent("error", str(error)))
        elif frame.message_type == MessageType.EVENT and frame.payload:
            code = frame.payload[0]
            event = {1: ("pick_success", "抓取并放置完成"), 2: ("pick_failed", "抓取最终失败"), 3: ("info", "压力不足，固件正在重试")}.get(code)
            if event:
                self._events.put(LinkEvent(*event))
        elif frame.message_type == MessageType.ACK and len(frame.payload) == 2:
            command, result = frame.payload
            self._pending.pop(frame.sequence, None)
            if result != 0:
                detail = f"固件拒绝命令 0x{command:02X}"
                kind = "pick_failed" if command == int(MessageType.PICK) else "error"
                self._events.put(LinkEvent(kind, detail))
        elif frame.message_type == MessageType.ERROR:
            code = frame.payload[0] if frame.payload else 0
            self.status.last_error = f"固件错误 0x{code:02X}"
            self._events.put(LinkEvent("error", self.status.last_error))

    def tick(self) -> None:
        """每秒发送 QUERY_STATUS，既刷新状态也是固件通信看门狗心跳。"""
        now = monotonic()
        if now - self._last_query >= 1.0 and self.status.connected:
            self.query_status()
            self._last_query = now

    def poll_events(self) -> list[LinkEvent]:
        """非阻塞取出接收线程产生的全部事件。"""
        events: list[LinkEvent] = []
        while True:
            try:
                events.append(self._events.get_nowait())
            except Empty:
                return events

    def send_pick(self, task: PickTask) -> None:
        """把毫米坐标和颜色编号编码为 7 字节 PICK payload。"""
        self._send(MessageType.PICK, make_pick_payload(task.x_mm, task.y_mm, task.z_mm, CLASS_IDS[task.object_class]))

    def send_joints(self, angles: tuple[float, float, float, float, float]) -> None:
        """把五个角度以 0.1° 单位发送。"""
        self._send(MessageType.MOVE_JOINTS, make_joint_payload(angles))

    def home(self) -> None:
        """发送无 payload 的 HOME 命令。"""
        self._send(MessageType.HOME)

    def emergency_stop(self) -> None:
        """发送急停并立即更新本地显示，不等待下一帧 STATUS。"""
        self._send(MessageType.EMERGENCY_STOP)
        self.status.emergency_stop = True

    def clear_stop(self) -> None:
        """请求固件解除急停；固件会自动开始回零。"""
        self._send(MessageType.CLEAR_STOP)

    def query_status(self) -> None:
        """发送状态查询，也是通信看门狗心跳。"""
        self._send(MessageType.QUERY_STATUS)

    def close(self) -> None:
        """通知线程退出、限时等待并关闭串口句柄。"""
        self._stop.set()
        if self._thread.is_alive():
            self._thread.join(timeout=0.5)
        self._port.close()
        self.status.connected = False
