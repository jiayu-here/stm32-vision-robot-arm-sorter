# 13 GitHub 发布配置

本文给出本项目首次上传 GitHub 时建议直接填写的仓库名称、About、Topics、设置和命令。这里只是发布配置说明；在真正上传前仍应重新运行测试并检查 `git status`。

## 1. 推荐仓库信息

| 字段 | 建议值 |
| --- | --- |
| Repository name | `stm32-vision-robot-arm-sorter` |
| Visibility | `Public` |
| Default branch | `main` |
| License | 已在仓库中提供 MIT License，不要在 GitHub 创建页重复添加 |
| README | 已在仓库中提供，不要在 GitHub 创建页重复初始化 |
| `.gitignore` | 已在仓库中提供，不要在 GitHub 创建页重复生成 |

### About description

复制下面这一行到仓库首页右侧 **About -> Description**：

```text
Vision-guided STM32F103 robotic arm sorter with OpenCV, FreeRTOS, inverse kinematics, force feedback, simulation, and reproducible firmware builds.
```

该描述长度适合 GitHub About，并准确说明了主控、视觉、实时系统、控制方法、反馈、仿真和构建能力，没有声称已经通过实机验证。

### Website

当前没有项目网站，保持空白。以后若启用 GitHub Pages，再填写 Pages 地址，不要把本机路径写入 Website。

### Topics

建议按下面顺序添加：

```text
stm32
stm32f103
freertos
opencv
python
robotics
robot-arm
computer-vision
embedded-systems
inverse-kinematics
serial-communication
color-detection
cmake
```

## 2. 推荐仓库设置

在 **Settings -> General** 中建议：

- 开启 Issues，用于接线、标定、兼容性和缺陷反馈。
- 保留 Actions，用于自动测试 Python 上位机和交叉编译固件。
- Projects 按需开启；当前版本没有维护看板时可以关闭。
- Wiki 关闭，避免和 `docs/` 形成两个内容来源。
- Discussions 暂不开启；有稳定使用者后再开。
- Allow squash merging 开启，保持主分支历史简洁。
- Automatically delete head branches 开启。
- 不启用 GitHub 自动生成 README、License 或 `.gitignore`，本仓库已经包含这些文件。

在首次推送和 CI 成功后，可对 `main` 建立分支规则：

- Require a pull request before merging。
- Require status checks to pass，选择 `Python tests` 和 `Firmware build`。
- Require conversation resolution before merging。
- 不必对个人第一次上传强制签名提交；若以后多人维护可再开启。

## 3. 首次上传前检查

在项目根目录执行：

```powershell
.\运行全部测试.ps1
git status --short
```

确认以下内容没有进入暂存区：

- `pc_app/.venv/`
- `__pycache__/`、`*.pyc`
- `firmware/build*/`
- `firmware/output/*.elf`、`firmware/output/*.map`
- `release/*.zip`
- 本机串口、密钥、账号、绝对路径或其他个人隐私

仓库中的 `firmware/vendor/` 是构建所需的 STM32CubeF1 和 FreeRTOS 依赖；`.gitattributes` 已把它标记为 `linguist-vendored`，GitHub 语言统计会更准确。

## 4. 首次创建和上传命令

只有在明确要正式上传时才执行。当前目录尚未初始化 Git 时，可使用：

```powershell
git init -b main
git add .
git status
git commit -m "Initial release: STM32 vision robotic arm sorter"
gh repo create stm32-vision-robot-arm-sorter --public --source . --remote origin --push
```

随后配置 About 和 Topics：

```powershell
gh repo edit --description "Vision-guided STM32F103 robotic arm sorter with OpenCV, FreeRTOS, inverse kinematics, force feedback, simulation, and reproducible firmware builds."
gh repo edit --add-topic stm32 --add-topic stm32f103 --add-topic freertos --add-topic opencv --add-topic python --add-topic robotics --add-topic robot-arm --add-topic computer-vision --add-topic embedded-systems --add-topic inverse-kinematics --add-topic serial-communication --add-topic color-detection --add-topic cmake
gh repo edit --enable-issues --enable-wiki=false
```

上传后进入仓库的 **Actions** 页面，确认 `Python tests` 与 `Firmware build` 均为绿色，再考虑设置 `main` 分支保护。

## 5. Release 建议

项目版本位于 `VERSION.txt`。首个 Release 建议：

| 字段 | 建议值 |
| --- | --- |
| Tag | `v1.0.0` |
| Release title | `v1.0.0 - Simulation and firmware baseline` |
| Asset | `release/robot_arm_sorter_v1.0_source_and_docs.zip` |

Release 说明应明确写出：软件仿真和固件构建已验证，但真实机械臂尚未完成装机测试；实机使用者必须按 `docs/12_首次上电与每日操作检查表.md` 完成安全检查。
