"""上下位机二进制串口协议的编码、解析和 payload 转换。

帧格式为 ``AA 55 | version | type | seq | length_le | payload | crc_le``。
所有多字节整数使用小端序，与 Cortex-M3 原生字节序一致。CRC 只覆盖
version 到 payload，不覆盖两个帧头字节和 CRC 自身。协议详情见
``docs/05_串口协议.md``。
"""

from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum
import struct


SOF = b"\xAA\x55"
VERSION = 1
MAX_PAYLOAD = 64


class MessageType(IntEnum):
    """命令和返回消息编号；数值必须与固件 ``protocol.h`` 完全一致。"""
    HELLO = 0x01
    MOVE_JOINTS = 0x10
    PICK = 0x11
    EMERGENCY_STOP = 0x12
    HOME = 0x13
    SET_MODE = 0x14
    QUERY_STATUS = 0x15
    CLEAR_STOP = 0x16
    ACK = 0x80
    STATUS = 0x81
    EVENT = 0x82
    ERROR = 0xE0


def crc16_ccitt(data: bytes, initial: int = 0xFFFF) -> int:
    """计算 CRC16-CCITT-FALSE。

    多项式为 0x1021、初值为 0xFFFF、不反射、无末尾异或。测试向量
    ``b"123456789"`` 应得到 0x29B1。使用逐位实现是为了和 STM32 C 端
    容易逐行核对；当前帧最大 64 字节，不需要查表优化。
    """
    crc = initial
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


@dataclass(frozen=True)
class Frame:
    """已经解码或待编码的一帧协议数据。"""
    message_type: MessageType
    sequence: int
    payload: bytes = b""

    def encode(self) -> bytes:
        """编码完整串口帧，并检查协议规定的最大 payload 长度。"""
        if len(self.payload) > MAX_PAYLOAD:
            raise ValueError("payload exceeds 64 bytes")
        # 头部共 5 字节：version/type/sequence/uint16 length。
        body = struct.pack("<BBBH", VERSION, int(self.message_type), self.sequence & 0xFF, len(self.payload))
        body += self.payload
        return SOF + body + struct.pack("<H", crc16_ccitt(body))


class FrameParser:
    """可处理拆包、粘包、前缀噪声和坏 CRC 的增量解析器。

    串口一次 ``read`` 不保证返回一整帧，所以解析器保存未消费字节。
    ``feed`` 每次可返回 0、1 或多帧，且坏帧不会阻塞后续合法帧。
    """
    def __init__(self) -> None:
        """创建空的跨 read 字节缓存。"""
        self._buffer = bytearray()

    def feed(self, data: bytes) -> list[Frame]:
        """加入新字节并返回本次能够完整解析的所有合法帧。"""
        self._buffer.extend(data)
        frames: list[Frame] = []
        while True:
            start = self._buffer.find(SOF)
            if start < 0:
                # 只保留可能作为下一次帧头开头的单个 0xAA。
                self._buffer[:] = self._buffer[-1:] if self._buffer[-1:] == SOF[:1] else b""
                break
            if start:
                del self._buffer[:start]
            if len(self._buffer) < 9:
                break
            version, raw_type, sequence, length = struct.unpack_from("<BBBH", self._buffer, 2)
            total = 2 + 5 + length + 2
            if length > MAX_PAYLOAD:
                # 长度不可信时丢一个字节重新寻找 AA 55，避免永久失步。
                del self._buffer[0]
                continue
            if len(self._buffer) < total:
                break
            body = bytes(self._buffer[2 : 7 + length])
            expected = struct.unpack_from("<H", self._buffer, 7 + length)[0]
            del self._buffer[:total]
            if version != VERSION or crc16_ccitt(body) != expected:
                continue
            try:
                frames.append(Frame(MessageType(raw_type), sequence, body[5:]))
            except ValueError:
                continue
        return frames


def make_pick_payload(x_mm: float, y_mm: float, z_mm: float, class_id: int) -> bytes:
    """把抓取坐标编码成 ``int16 x/y/z + uint8 class`` 共 7 字节。

    坐标先四舍五入到毫米。int16 范围检查能在上位机提前暴露错误，
    不把溢出后的危险坐标发给机械臂。
    """
    values = [round(x_mm), round(y_mm), round(z_mm)]
    if any(not -32768 <= value <= 32767 for value in values):
        raise ValueError("coordinate is outside int16 range")
    return struct.pack("<hhhB", *values, class_id)


def make_joint_payload(angles_deg: tuple[float, float, float, float, float]) -> bytes:
    """把五个 0–180° 关节角编码为 0.1° 单位的 uint16。"""
    if len(angles_deg) != 5 or any(not 0 <= angle <= 180 for angle in angles_deg):
        raise ValueError("five joint angles in the 0..180 degree range are required")
    return struct.pack("<5H", *(round(angle * 10) for angle in angles_deg))


def parse_status_payload(payload: bytes) -> dict[str, object]:
    """解析固件 24 字节 ``RobotStatusSnapshot``。

    格式 ``<BBHH5HII`` 依次为状态、标志、压力、电压、五个角度、
    成功计数和失败计数。若 C 结构字段变化，必须同步修改这里和测试。
    """
    if len(payload) != struct.calcsize("<BBHH5HII"):
        raise ValueError("invalid STATUS payload length")
    state, flags, pressure, voltage, *rest = struct.unpack("<BBHH5HII", payload)
    return {
        "state": state,
        "busy": bool(flags & 0x01),
        "emergency_stop": bool(flags & 0x02),
        "pressure_raw": pressure,
        "voltage_mv": voltage,
        "joint_angles_deg": tuple(value / 10 for value in rest[:5]),
        "completed_picks": rest[5],
        "failed_picks": rest[6],
    }
