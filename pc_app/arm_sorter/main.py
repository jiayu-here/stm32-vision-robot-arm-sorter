"""命令行参数和图形程序入口。"""

from __future__ import annotations

import argparse

from .gui import SorterApp


def build_parser() -> argparse.ArgumentParser:
    """构造 CLI；仿真和实机选项互斥，未指定时默认仿真。"""
    parser = argparse.ArgumentParser(description="STM32 desktop robotic-arm sorting system")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--simulate", action="store_true", help="run with the synthetic camera and virtual robot (default)")
    mode.add_argument("--hardware", action="store_true", help="run with a USB camera and STM32 serial link")
    parser.add_argument("--camera", type=int, default=0, help="OpenCV camera index")
    parser.add_argument("--serial", default="", help="STM32 serial port, for example COM5")
    return parser


def main() -> int:
    """解析参数、创建窗口并进入 Tkinter 事件循环。"""
    args = build_parser().parse_args()
    app = SorterApp(simulate=not args.hardware, camera_index=args.camera, serial_port=args.serial)
    app.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
