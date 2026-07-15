# STM32 视觉机械臂自动分拣系统

[English](README.md) | [简体中文](README.zh-CN.md)

这是一套围绕 **STM32F103C8T6 蓝板**、**FreeRTOS**、**Python** 和 **OpenCV** 构建的完整桌面教学型机械臂分拣系统。工程覆盖颜色识别、四点手眼标定、逆运动学、带 CRC 的串口协议、压力反馈抓取确认、失败重试、安全保护，以及无需硬件即可运行的仿真器。

> [!IMPORTANT]
> 软件闭环、自动测试和固件交叉编译已经验证。开发期间没有机械臂实物，因此舵机零偏、真实连杆尺寸、摄像头标定、FSR 阈值、电气保护和实际抓取精度都必须在装机后验证。详情见[完成状态与限制](docs/08_完成状态与限制.md)。

## 项目状态

| 范围 | 状态 | 依据 |
| --- | --- | --- |
| Python 上位机和仿真器 | 已验证 | 14 项自动测试及 GUI 冒烟测试通过 |
| OpenCV 颜色识别 | 已在仿真画面验证 | 红、蓝、黄目标识别测试通过 |
| STM32F103 固件 | 编译通过 | 已生成 ELF、HEX、BIN、MAP 和容量报告 |
| 资源占用 | 已由链接器验证 | Flash 34,580 / 65,536 B；RAM 10,136 / 20,480 B |
| 实体机械臂与电气系统 | 尚未验证 | 需要装配、标定并完成 H01-H10 实机验收 |

## 主要功能

- 红、蓝、黄三色 HSV 分割、轮廓过滤、中心提取和画面标注。
- 默认 640 x 480 画面，使用四点 Homography 完成像素坐标到机械臂工作平面的变换。
- 手动关节控制、半自动点击抓取、全自动分拣三种模式。
- 最近目标优先、目标去重以及最多 20 项任务队列。
- 仿真摄像头和虚拟机械臂，不连接硬件也能跑通完整闭环。
- 带版本、序号和 CRC16-CCITT 校验的二进制 UART 数据帧。
- 5 路 50 Hz PWM、UART 中断接收和 ADC 采样。
- FreeRTOS 通信、动作、传感器、遥测四任务。
- 工作空间检查、逆运动学、关节限位和平滑插值。
- FSR 夹持确认、两次偏移重试和失败上报。
- 软件急停、硬件急停输入、限位输入和可选低电压保护。
- 可复现的 CMake/Ninja 固件构建与 STM32CubeProgrammer 烧录脚本。

## 系统架构

```mermaid
flowchart LR
    CAM["USB 摄像头"] --> CV["OpenCV 颜色识别"]
    CV --> CAL["四点手眼标定"]
    CAL --> QUEUE["任务队列与工作空间检查"]
    QUEUE --> UART["CRC16 串口协议"]
    UART --> MCU["STM32F103 + FreeRTOS"]
    MCU --> IK["逆运动学与平滑 PWM"]
    IK --> ARM["四轴机械臂 + 夹爪"]
    ARM --> FSR["FSR 压力反馈"]
    FSR --> MCU
    MCU --> UART
```

## 参考硬件

本工程按照最常见的低成本四轴舵机机械臂设计：

- STM32F103C8T6 蓝板、ST-Link V2、USB 转 TTL 模块。
- 底座、肩、肘、腕和夹爪 5 个舵机，常见选择为 DS3218 或 MG996R 等级。
- 独立稳压 5-6 V 大电流舵机电源。**禁止从蓝板 5 V/3.3 V 引脚给舵机供电。**
- 固定在工作台上方的 USB 摄像头。
- FSR 压力传感器与 10 kOhm 分压电阻、实体急停，以及可选限位开关。

完整采购表见 [docs/BOM.csv](docs/BOM.csv)。逐引脚接线、电源要求和首次上电步骤见[硬件 BOM 与接线](docs/02_硬件BOM与接线.md)和[首次上电检查表](docs/12_首次上电与每日操作检查表.md)。

## 软件要求

| 软件 | 用途 | 仅运行仿真是否需要 |
| --- | --- | --- |
| Windows 10/11、Python 3.11-3.13 | 上位机 | 需要 |
| OpenCV、NumPy、Pillow、pyserial | 视觉、界面和串口 | 由安装脚本自动安装 |
| CMake、Ninja、ARM GNU Toolchain | 固件编译 | 不需要 |
| STM32CubeProgrammer | ST-Link/UART 烧录 | 不需要 |
| STM32CubeMX | 查看 `robot_arm_f103.ioc` | 可选 |
| STM32CubeIDE | 代码浏览或调试 | 可选；可复现编译使用 CMake |

## 30 秒运行仿真

在 Windows 上克隆或下载仓库后，直接双击 `启动仿真.bat`，或者在 PowerShell 中运行：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\安装环境.ps1
.\启动仿真.bat
```

首次运行会创建 `pc_app/.venv` 并安装 Python 依赖。界面打开后选择“全自动”，点击“开始分拣”，仿真的红、蓝、黄目标会依次进入队列并从工作区消失。

## 编译与烧录固件

安装 CMake、Ninja 和 ARM GNU Toolchain 后运行：

```powershell
.\scripts\编译固件.ps1
```

产物位于 `firmware/output/`。使用 ST-Link/SWD 烧录时连接 `SWDIO -> PA13`、`SWCLK -> PA14`、`GND -> GND`、`3.3V -> 3.3V`，保持 `BOOT0=0`，然后运行：

```powershell
.\scripts\烧录固件.ps1 -Interface SWD
```

脚本会把 `firmware/output/robot_arm_f103.bin` 写入 `0x08000000`，校验后复位。完整的软件安装、UART Bootloader、CubeMX 和故障排查方法见[安装与运行](docs/03_安装与运行.md)。

## 实机连接与控制

1. 按接线文档完成布线，并在规定步骤中先拆下舵机臂或舵盘。
2. 测量实际连杆长度，配置各舵机方向、中位和安全角度范围。
3. 固定摄像头，采集工作平面四个点并保存 Homography 参数。
4. 测量夹爪空载值和夹持值，把 FSR 阈值设在两者之间。
5. 先测试手动模式、急停和单个关节，确认安全后再启用全自动。
6. 在设备管理器确认 USB 转 TTL 的端口号，例如 `COM5`，然后运行：

```powershell
.\启动实机.ps1 -Port COM5 -Camera 0
```

所有常用参数集中在[配置参数速查表](docs/11_配置参数速查表.md)。完整流程见[从零开始完整操作手册](docs/00_从零开始完整操作手册.md)和[标定与实机调试](docs/04_标定与实机调试.md)。

## 测试

同时执行上位机自动测试和固件交叉编译：

```powershell
.\运行全部测试.ps1
```

只有协议、标定、运动学、视觉、控制器仿真和固件编译全部成功时命令才会通过。GitHub Actions 会在每次 push 和 pull request 时重复运行 Python 测试和 ARM 固件构建。

## 仓库结构

```text
.
|-- pc_app/                  Python 上位机、配置和测试
|-- firmware/                STM32 HAL + FreeRTOS 固件与 CMake 工程
|   |-- Core/                项目自行编写的固件代码
|   |-- vendor/              STM32CubeF1 1.8.6 依赖
|   `-- output/              本地 ELF/HEX/BIN/MAP 产物
|-- docs/                    设计、接线、操作、标定和验收文档
|-- scripts/                 构建、烧录和发布脚本
|-- .github/                 CI、Issue 表单和 PR 模板
|-- 安装环境.ps1             Python 环境安装
|-- 启动仿真.bat             无硬件仿真启动器
|-- 启动实机.ps1             实机摄像头与串口启动器
`-- 运行全部测试.ps1         上位机测试和固件构建
```

## 文档导航

- [从零开始完整操作手册](docs/00_从零开始完整操作手册.md)
- [系统设计](docs/01_系统设计.md)
- [硬件 BOM 与接线](docs/02_硬件BOM与接线.md)
- [安装与运行](docs/03_安装与运行.md)
- [标定与实机调试](docs/04_标定与实机调试.md)
- [串口协议](docs/05_串口协议.md)
- [固件设计](docs/06_固件设计.md)
- [测试与验收](docs/07_测试与验收.md)
- [完成状态与限制](docs/08_完成状态与限制.md)
- [代码阅读与修改指南](docs/10_代码阅读与修改指南.md)
- [GitHub 发布配置](docs/13_GitHub发布配置.md)

## 贡献与许可

欢迎改进本项目。提交前请阅读 [CONTRIBUTING.md](CONTRIBUTING.md)，明确保留安全限位，新增或修改功能时同步补充测试；除非是在有意更新上游依赖，否则不要修改 `firmware/vendor/`。

本项目采用 [MIT License](LICENSE)。STM32CubeF1 和 FreeRTOS 部分保留各自的上游许可证，详情见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
