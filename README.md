# STM32 Vision-Guided Robotic Arm Sorter

[English](README.md) | [简体中文](README.zh-CN.md)

A complete educational desktop robotic-arm sorting system built around the **STM32F103C8T6 Blue Pill**, **FreeRTOS**, **Python**, and **OpenCV**. It covers color-based object detection, four-point camera-to-arm calibration, inverse kinematics, a CRC-protected serial protocol, force-feedback grasp confirmation, automatic retry, safety checks, and a hardware-free simulator.

> [!IMPORTANT]
> The software loop, automated tests, and firmware cross-build have been verified. No physical arm was available during development. Servo zero offsets, link dimensions, camera calibration, FSR thresholds, electrical protection, and real grasp accuracy must therefore be validated on the assembled hardware. See [Completion status and limitations](docs/08_完成状态与限制.md).

## Project status

| Area | Status | Evidence |
| --- | --- | --- |
| PC application and simulator | Verified | 14 automated tests and GUI smoke test passed |
| OpenCV color detection | Verified with generated simulator frames | Red, blue, and yellow detection tests pass |
| STM32F103 firmware | Builds successfully | ELF, HEX, BIN, MAP, and size report generated |
| Resource usage | Verified by linker | 34,580 / 65,536 B Flash; 10,136 / 20,480 B RAM |
| Physical arm and electronics | Not yet verified | Requires assembly, calibration, and H01-H10 hardware acceptance |

## Features

- Red, blue, and yellow HSV segmentation, contour filtering, center extraction, and overlay rendering.
- Four-point homography from 640 x 480 image coordinates to the arm work plane.
- Manual joint control, semi-automatic click-to-pick, and fully automatic sorting.
- Nearest-object priority, target de-duplication, and a 20-item task queue.
- A simulated camera and virtual arm for end-to-end use without hardware.
- Versioned binary UART frames with sequence numbers and CRC16-CCITT.
- Five 50 Hz PWM outputs, interrupt-driven UART reception, and ADC sampling.
- FreeRTOS communication, motion, sensor, and telemetry tasks.
- Workspace validation, inverse kinematics, joint limits, and smooth interpolation.
- FSR grasp confirmation, two offset retries, and failure reporting.
- Software emergency stop, hardware E-stop input, limit input, and optional undervoltage protection.
- Reproducible CMake/Ninja firmware build and STM32CubeProgrammer flashing scripts.

## System architecture

```mermaid
flowchart LR
    CAM["USB camera"] --> CV["OpenCV color detection"]
    CV --> CAL["Four-point hand-eye calibration"]
    CAL --> QUEUE["Task queue and workspace validation"]
    QUEUE --> UART["CRC16 UART protocol"]
    UART --> MCU["STM32F103 + FreeRTOS"]
    MCU --> IK["Inverse kinematics and smooth PWM"]
    IK --> ARM["4-axis arm + gripper"]
    ARM --> FSR["FSR force feedback"]
    FSR --> MCU
    MCU --> UART
```

## Reference hardware

The design assumes the most common low-cost four-axis servo arm:

- STM32F103C8T6 Blue Pill, ST-Link V2, and USB-to-TTL adapter.
- Base, shoulder, elbow, wrist, and gripper servos; DS3218 or MG996R-class units are typical.
- Independent regulated 5-6 V high-current servo supply. **Never power the servos from the Blue Pill 5 V/3.3 V pin.**
- USB camera mounted above the work plane.
- FSR pressure sensor with a 10 kOhm divider, physical E-stop, and optional limit switch.

The exact bill of materials is in [docs/BOM.csv](docs/BOM.csv). Pin-by-pin wiring, power rules, and first-power-on checks are documented in [Hardware BOM and wiring](docs/02_硬件BOM与接线.md) and [First power-on checklist](docs/12_首次上电与每日操作检查表.md).

## Software requirements

| Component | Purpose | Required for simulation |
| --- | --- | --- |
| Windows 10/11 and Python 3.11-3.13 | PC application | Yes |
| OpenCV, NumPy, Pillow, pyserial | Vision, GUI, and serial transport | Installed by the setup script |
| CMake, Ninja, ARM GNU Toolchain | Firmware build | No |
| STM32CubeProgrammer | ST-Link/UART flashing | No |
| STM32CubeMX | Inspecting `robot_arm_f103.ioc` | Optional |
| STM32CubeIDE | Alternative code browsing/debugging | Optional; the reproducible build uses CMake |

## Quick start: no hardware required

On Windows, clone or download the repository, then either double-click `启动仿真.bat` or run:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\安装环境.ps1
.\启动仿真.bat
```

The first run creates `pc_app/.venv` and installs the Python dependencies. In the application, select **Fully automatic** and click **Start sorting**. The simulated red, blue, and yellow objects will be queued and removed from the work area.

## Build and flash the firmware

Install CMake, Ninja, and the ARM GNU Toolchain, then run:

```powershell
.\scripts\编译固件.ps1
```

Build artifacts are written to `firmware/output/`. To program through ST-Link/SWD, connect `SWDIO -> PA13`, `SWCLK -> PA14`, `GND -> GND`, and `3.3V -> 3.3V`, keep `BOOT0=0`, and run:

```powershell
.\scripts\烧录固件.ps1 -Interface SWD
```

The script writes `firmware/output/robot_arm_f103.bin` to address `0x08000000`, verifies it, and resets the MCU. Full installation, UART bootloader, CubeMX, and troubleshooting instructions are in [Installation and runtime](docs/03_安装与运行.md).

## Connect and control real hardware

1. Complete the wiring and first-power-on checklist with servo horns disconnected where instructed.
2. Measure the real link lengths and set the servo directions, neutral points, and safe limits.
3. Fix the camera, collect four work-plane points, and save the homography.
4. Measure the open/holding FSR values and set a threshold between them.
5. Test manual mode, E-stop, and one joint at a time before enabling automatic sorting.
6. Find the USB-to-TTL port in Device Manager, for example `COM5`, then start:

```powershell
.\启动实机.ps1 -Port COM5 -Camera 0
```

All user-facing parameters are summarized in [Configuration quick reference](docs/11_配置参数速查表.md). The complete procedure is in the [zero-to-running manual](docs/00_从零开始完整操作手册.md) and [calibration guide](docs/04_标定与实机调试.md).

## Test

Run the PC test suite and firmware cross-build together:

```powershell
.\运行全部测试.ps1
```

The command succeeds only when protocol, calibration, kinematics, vision, controller simulation, and firmware build all pass. GitHub Actions repeats the Python tests and ARM firmware build on every push and pull request.

## Repository layout

```text
.
|-- pc_app/                  Python application, configuration, and tests
|-- firmware/                STM32 HAL + FreeRTOS firmware and CMake project
|   |-- Core/                Project-authored firmware code
|   |-- vendor/              STM32CubeF1 1.8.6 dependencies
|   `-- output/              Local ELF/HEX/BIN/MAP build outputs
|-- docs/                    Design, wiring, operation, calibration, and validation
|-- scripts/                 Build, flashing, and release scripts
|-- .github/                 CI, issue forms, and pull request template
|-- 安装环境.ps1             Python environment setup
|-- 启动仿真.bat             Hardware-free simulator launcher
|-- 启动实机.ps1             Real-camera and serial launcher
`-- 运行全部测试.ps1         PC tests plus firmware build
```

## Documentation

- [Complete operating manual](docs/00_从零开始完整操作手册.md)
- [System design](docs/01_系统设计.md)
- [Hardware BOM and wiring](docs/02_硬件BOM与接线.md)
- [Installation and runtime](docs/03_安装与运行.md)
- [Calibration and hardware commissioning](docs/04_标定与实机调试.md)
- [Serial protocol](docs/05_串口协议.md)
- [Firmware design](docs/06_固件设计.md)
- [Test and acceptance](docs/07_测试与验收.md)
- [Completion status and limitations](docs/08_完成状态与限制.md)
- [Code reading and modification guide](docs/10_代码阅读与修改指南.md)
- [GitHub publication settings](docs/13_GitHub发布配置.md)

The detailed engineering documents are currently written in Simplified Chinese; this README provides the English project entry point.

## Contributing and license

Contributions are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md), keep safety limits explicit, add or update tests, and do not edit `firmware/vendor/` except when intentionally updating the upstream dependency set.

This project is released under the [MIT License](LICENSE). STM32CubeF1 and FreeRTOS components retain their upstream licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
