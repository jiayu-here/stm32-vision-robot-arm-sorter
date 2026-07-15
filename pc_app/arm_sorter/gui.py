"""Tkinter 图形界面和 50 ms 主控制循环。

GUI 只负责显示、收集用户操作和调度各模块；图像算法在 ``vision``，
任务逻辑在 ``controller``，串口在线程中读取。Tkinter 组件只从主线程
更新，避免跨线程 UI 崩溃。
"""

from __future__ import annotations

from datetime import datetime
from pathlib import Path
import tkinter as tk
from tkinter import messagebox, ttk

import cv2
from PIL import Image, ImageTk

from .calibration import DEFAULT_ROBOT_POINTS, WorkspaceCalibration
from .camera import OpenCVCamera, SyntheticCamera
from .controller import SortingController
from .links import SerialRobotLink, VirtualRobotLink
from .models import ControlMode, Detection
from .vision import ColorDetector


class SorterApp(tk.Tk):
    """机械臂分拣系统主窗口。"""
    def __init__(self, simulate: bool = True, camera_index: int = 0, serial_port: str = "") -> None:
        """创建仿真或实机运行环境并启动周期更新。

        ``simulate=True`` 不访问任何硬件；实机模式要求非空串口名，并在
        初始化阶段打开摄像头和串口，失败会阻止进入一个假在线界面。
        """
        super().__init__()
        self.title("机械臂智能分拣系统 v1.0")
        self.geometry("1220x780")
        self.minsize(1080, 700)
        self.configure(bg="#18211f")
        self.protocol("WM_DELETE_WINDOW", self._close)

        self.project_root = Path(__file__).resolve().parents[2]
        self.calibration_path = self.project_root / "pc_app" / "config" / "calibration.json"
        self.calibration = self._load_calibration()
        self.detector = ColorDetector(self.calibration)
        self.simulate = simulate
        # 相机和机械臂链路成对选择，后续控制器完全不区分二者。
        if simulate:
            self.camera = SyntheticCamera(self.calibration)
            self.link = VirtualRobotLink(self.camera.remove_nearest)
        else:
            if not serial_port:
                raise ValueError("hardware mode requires --serial COMx")
            self.camera = OpenCVCamera(camera_index)
            self.link = SerialRobotLink(serial_port)
        self.controller = SortingController(self.link, self._log)
        self.last_detections: list[Detection] = []
        self._photo: ImageTk.PhotoImage | None = None
        self._calibration_clicks: list[tuple[float, float]] | None = None

        self._build_style()
        self._build_ui()
        self._log("仿真模式已就绪" if simulate else f"实机模式已连接：{serial_port}")
        self.after(30, self._update_loop)

    def _load_calibration(self) -> WorkspaceCalibration:
        """优先加载用户标定；文件缺失/损坏时安全回退到仿真矩阵。"""
        try:
            return WorkspaceCalibration.load(self.calibration_path)
        except (OSError, ValueError, KeyError):
            return WorkspaceCalibration.default()

    def _build_style(self) -> None:
        """集中设置 ttk 配色和字体，避免各控件重复样式参数。"""
        style = ttk.Style(self)
        style.theme_use("clam")
        style.configure("TFrame", background="#18211f")
        style.configure("Card.TFrame", background="#22302c")
        style.configure("TLabel", background="#22302c", foreground="#e8f2ee", font=("Microsoft YaHei UI", 10))
        style.configure("Title.TLabel", background="#18211f", foreground="#6ee7b7", font=("Microsoft YaHei UI", 18, "bold"))
        style.configure("TButton", font=("Microsoft YaHei UI", 10), padding=7)
        style.configure("Danger.TButton", foreground="white", background="#b42318")

    def _build_ui(self) -> None:
        """创建视频、控制、状态、手动关节、标定和日志六个区域。"""
        header = ttk.Frame(self)
        header.pack(fill="x", padx=18, pady=(14, 8))
        ttk.Label(header, text="机械臂智能分拣系统", style="Title.TLabel").pack(side="left")
        self.connection_label = ttk.Label(header, text="● 仿真在线" if self.simulate else "● 串口在线")
        self.connection_label.pack(side="right")

        body = ttk.Frame(self)
        body.pack(fill="both", expand=True, padx=18, pady=8)
        left = ttk.Frame(body, style="Card.TFrame")
        left.pack(side="left", fill="both", expand=True, padx=(0, 10))
        right = ttk.Frame(body, width=360)
        right.pack(side="right", fill="y")

        self.video_label = ttk.Label(left, anchor="center")
        self.video_label.pack(fill="both", expand=True, padx=10, pady=10)
        self.video_label.bind("<Button-1>", self._video_clicked)

        controls = ttk.Frame(right, style="Card.TFrame")
        controls.pack(fill="x", pady=(0, 10))
        ttk.Label(controls, text="运行控制", font=("Microsoft YaHei UI", 12, "bold")).pack(anchor="w", padx=12, pady=(10, 6))
        mode_row = ttk.Frame(controls, style="Card.TFrame")
        mode_row.pack(fill="x", padx=12)
        ttk.Label(mode_row, text="模式").pack(side="left")
        self.mode_var = tk.StringVar(value=ControlMode.AUTO.value)
        mode_box = ttk.Combobox(mode_row, state="readonly", textvariable=self.mode_var, values=[mode.value for mode in ControlMode], width=12)
        mode_box.pack(side="right")
        mode_box.bind("<<ComboboxSelected>>", self._mode_changed)
        button_row = ttk.Frame(controls, style="Card.TFrame")
        button_row.pack(fill="x", padx=12, pady=10)
        self.start_button = ttk.Button(button_row, text="开始分拣", command=self._toggle_running)
        self.start_button.pack(side="left", expand=True, fill="x", padx=(0, 5))
        ttk.Button(button_row, text="回零", command=self.link.home).pack(side="left", expand=True, fill="x", padx=5)
        ttk.Button(button_row, text="急停", style="Danger.TButton", command=self._emergency_stop).pack(side="left", expand=True, fill="x", padx=(5, 0))
        ttk.Button(controls, text="解除急停", command=self.link.clear_stop).pack(fill="x", padx=12, pady=(0, 10))

        status = ttk.Frame(right, style="Card.TFrame")
        status.pack(fill="x", pady=(0, 10))
        ttk.Label(status, text="实时状态", font=("Microsoft YaHei UI", 12, "bold")).pack(anchor="w", padx=12, pady=(10, 6))
        self.status_var = tk.StringVar()
        ttk.Label(status, textvariable=self.status_var, justify="left").pack(anchor="w", padx=12, pady=(0, 10))

        manual = ttk.Frame(right, style="Card.TFrame")
        manual.pack(fill="x", pady=(0, 10))
        ttk.Label(manual, text="手动关节控制", font=("Microsoft YaHei UI", 12, "bold")).pack(anchor="w", padx=12, pady=(10, 4))
        self.joint_vars: list[tk.DoubleVar] = []
        for name, initial in zip(("底座", "肩", "肘", "腕", "夹爪"), (90, 90, 90, 90, 20)):
            row = ttk.Frame(manual, style="Card.TFrame")
            row.pack(fill="x", padx=12)
            ttk.Label(row, text=name, width=5).pack(side="left")
            value = tk.DoubleVar(value=initial)
            self.joint_vars.append(value)
            ttk.Scale(row, from_=0, to=180, variable=value).pack(side="left", fill="x", expand=True)
            ttk.Label(row, textvariable=value, width=5).pack(side="right")
        ttk.Button(manual, text="发送关节角", command=self._send_joints).pack(fill="x", padx=12, pady=8)

        calibration = ttk.Frame(right, style="Card.TFrame")
        calibration.pack(fill="x", pady=(0, 10))
        ttk.Label(calibration, text="手眼标定", font=("Microsoft YaHei UI", 12, "bold")).pack(anchor="w", padx=12, pady=(10, 4))
        ttk.Button(calibration, text="开始四点标定", command=self._start_calibration).pack(fill="x", padx=12, pady=(2, 10))

        log_card = ttk.Frame(right, style="Card.TFrame")
        log_card.pack(fill="both", expand=True)
        ttk.Label(log_card, text="系统日志", font=("Microsoft YaHei UI", 12, "bold")).pack(anchor="w", padx=12, pady=(10, 4))
        self.log_text = tk.Text(log_card, height=9, bg="#111916", fg="#d7e7e1", insertbackground="white", relief="flat", font=("Consolas", 9))
        self.log_text.pack(fill="both", expand=True, padx=12, pady=(0, 10))

    def _update_loop(self) -> None:
        """每 50 ms 执行一次采图→检测→控制→显示→状态刷新。

        所有操作都必须快速返回；串口读取放在后台线程，机械动作使用事件，
        因此不会阻塞 Tkinter 消息循环。
        """
        ok, frame = self.camera.read()
        if ok and frame is not None:
            self.last_detections = self.detector.detect(frame)
            self.controller.update(self.last_detections)
            annotated = self.detector.annotate(frame, self.last_detections)
            self._show_frame(annotated)
        status = self.link.status
        self.status_var.set(
            f"连接：{'是' if status.connected else '否'}    忙碌：{'是' if status.busy else '否'}\n"
            f"压力：{status.pressure_raw}    电压：{status.voltage_mv / 1000:.2f} V\n"
            f"队列：{len(self.controller.scheduler)}    成功：{status.completed_picks}\n"
            f"失败：{status.failed_picks}    急停：{'是' if status.emergency_stop else '否'}"
        )
        self.after(50, self._update_loop)

    def _show_frame(self, frame) -> None:
        """BGR 转 RGB，按显示区等比例缩放后交给 Tkinter。"""
        rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        image = Image.fromarray(rgb)
        max_width = max(320, self.video_label.winfo_width() - 20)
        max_height = max(240, self.video_label.winfo_height() - 20)
        image.thumbnail((max_width, max_height), Image.Resampling.LANCZOS)
        # 保存实例引用；否则 PhotoImage 会被垃圾回收，界面出现空白。
        self._photo = ImageTk.PhotoImage(image=image)
        self.video_label.configure(image=self._photo)

    def _video_clicked(self, event) -> None:
        """处理标定点点击或半自动目标点击，两种状态互斥。"""
        pixel_x, pixel_y = self._event_to_frame(event.x, event.y)
        if self._calibration_clicks is not None:
            self._calibration_clicks.append((pixel_x, pixel_y))
            self._log(f"标定点 {len(self._calibration_clicks)}/4：({pixel_x:.0f}, {pixel_y:.0f})")
            if len(self._calibration_clicks) == 4:
                try:
                    self.calibration = WorkspaceCalibration.from_points(self._calibration_clicks, DEFAULT_ROBOT_POINTS.tolist())
                    self.calibration.save(self.calibration_path)
                    self.detector.calibration = self.calibration
                    self._log("四点标定已保存")
                except ValueError as error:
                    messagebox.showerror("标定失败", str(error))
                self._calibration_clicks = None
            return
        if self.controller.mode != ControlMode.SEMI_AUTO or not self.last_detections:
            return
        nearest = min(self.last_detections, key=lambda detection: (detection.pixel_x - pixel_x) ** 2 + (detection.pixel_y - pixel_y) ** 2)
        self.controller.queue_detection(nearest)
        self.controller.set_running(True)

    def _event_to_frame(self, event_x: float, event_y: float) -> tuple[float, float]:
        """把 Label 内点击位置反算到原始 640×480 图像坐标。

        图像按比例缩放且居中，必须扣除黑边偏移；结果被钳位到画面范围，
        防止点到边框产生负坐标。
        """
        image_width = self._photo.width() if self._photo else 640
        image_height = self._photo.height() if self._photo else 480
        offset_x = max(0.0, (self.video_label.winfo_width() - image_width) / 2.0)
        offset_y = max(0.0, (self.video_label.winfo_height() - image_height) / 2.0)
        pixel_x = min(639.0, max(0.0, (event_x - offset_x) * 640.0 / image_width))
        pixel_y = min(479.0, max(0.0, (event_y - offset_y) * 480.0 / image_height))
        return pixel_x, pixel_y

    def _start_calibration(self) -> None:
        """暂停控制并进入四点收集状态。"""
        self.controller.set_running(False)
        self._calibration_clicks = []
        messagebox.showinfo("四点标定", "请依次点击工作区：左上、右上、右下、左下。对应坐标见 docs/04_标定与实机调试.md。")

    def _mode_changed(self, _event=None) -> None:
        """响应下拉框变化，让控制器清理旧模式任务。"""
        self.controller.set_mode(ControlMode(self.mode_var.get()))
        self.start_button.configure(text="开始分拣")

    def _toggle_running(self) -> None:
        """切换自动发送状态；手动模式不使用开始按钮。"""
        if self.controller.mode == ControlMode.MANUAL:
            messagebox.showinfo("手动模式", "请使用关节滑块控制。")
            return
        self.controller.set_running(not self.controller.running)
        self.start_button.configure(text="暂停分拣" if self.controller.running else "开始分拣")

    def _send_joints(self) -> None:
        """读取五个滑块并发送；链路拒绝会弹出明确错误。"""
        try:
            self.link.send_joints(tuple(value.get() for value in self.joint_vars))
        except (RuntimeError, ValueError) as error:
            messagebox.showerror("控制失败", str(error))

    def _emergency_stop(self) -> None:
        """先停止上位机调度和清队列，再向机械臂发送急停。"""
        self.controller.set_running(False)
        self.controller.scheduler.clear()
        self.link.emergency_stop()
        self.start_button.configure(text="开始分拣")

    def _log(self, message: str) -> None:
        """向日志追加本地时间，窗口尚未构建完成时安全忽略。"""
        if not hasattr(self, "log_text"):
            return
        self.log_text.insert("end", f"[{datetime.now():%H:%M:%S}] {message}\n")
        self.log_text.see("end")

    def _close(self) -> None:
        """按相机→链路→窗口顺序释放资源，避免后台线程占用 COM 口。"""
        self.camera.release()
        self.link.close()
        self.destroy()
