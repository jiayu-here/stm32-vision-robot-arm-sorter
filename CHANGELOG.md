# Changelog

All notable project changes are documented in this file. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.0.0] - 2026-07-15

### Added

- Python/OpenCV desktop application with red, blue, and yellow object detection.
- Hardware-free simulated camera and robotic arm closed loop.
- Manual, semi-automatic click-to-pick, and fully automatic sorting modes.
- Four-point homography calibration, task queue, and workspace validation.
- Versioned UART protocol with CRC16-CCITT and sequence numbers.
- STM32F103C8T6 HAL + FreeRTOS firmware with five servo outputs, ADC sensing, telemetry, inverse kinematics, smooth motion, force confirmation, retry, and safety inputs.
- CMake/Ninja ARM build, CubeProgrammer flashing, test, and release scripts.
- Detailed Chinese documentation for setup, wiring, operation, calibration, code, and acceptance.
- English and Simplified Chinese repository entry points, GitHub Actions, issue forms, and pull request guidance.

### Verification

- 14 Python automated tests passed.
- PC GUI smoke test passed.
- Firmware built successfully at 34,580 / 65,536 B Flash and 10,136 / 20,480 B RAM.

### Known limitations

- No physical robotic arm was available for this release. Mechanical dimensions, servo calibration, camera mapping, FSR force thresholds, electrical protection, and physical grasp performance remain to be verified on assembled hardware.
