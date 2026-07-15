# Contributing

Thank you for helping improve the STM32 vision-guided robotic arm sorter.

## Before changing code

1. Read [README.md](README.md) or [README.zh-CN.md](README.zh-CN.md).
2. Review the [completion boundaries](docs/08_完成状态与限制.md) and do not present untested hardware behavior as verified.
3. Keep project changes out of `firmware/vendor/` unless the purpose is an intentional STM32CubeF1 or FreeRTOS dependency update.

## Development workflow

1. Create a short-lived branch from `main`.
2. Make the smallest change that solves the issue.
3. Add or update tests under `pc_app/tests/` when Python behavior changes.
4. Update the relevant document when wiring, configuration, protocol, or safety behavior changes.
5. Run the complete local check on Windows:

```powershell
.\运行全部测试.ps1
```

6. Open a pull request and describe the behavior, verification performed, hardware used, and remaining limitations.

## Code and safety expectations

- Python code should remain compatible with Python 3.11-3.13.
- Firmware must fit the official STM32F103C8T6 limits: 64 KB Flash and 20 KB RAM.
- Keep coordinate units, UART frame fields, servo directions, and limit values explicit.
- Do not bypass workspace, joint-limit, E-stop, or pressure checks for convenience.
- Never imply that software emergency stop replaces physical power isolation.
- Comment the reason behind hardware-specific constants and non-obvious control decisions.

## Reporting a problem

Use the GitHub issue forms. Include the operating system, Python version, board, wiring, power supply, camera, command used, complete error output, and whether the problem occurs in simulation or only on hardware.
