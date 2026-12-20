# 输入源助手 · mi-monitor-tools

为 **REDMI G Pro 27U** 编写的非官方 Android 应用。比如电脑接 HDMI 1、游戏机接 HDMI 2，电脑休眠后，如果显示器提示无信号，助手会按设定顺序尝试其他接口。首次安装默认关闭自动切换。

[下载 v0.1.0 安装包](https://github.com/ghtz08/mi-monitor-tools/releases/download/v0.1.0/MiAutoInput-v0.1.0.apk) · [版本说明与校验文件](https://github.com/ghtz08/mi-monitor-tools/releases/tag/v0.1.0) · [反馈问题](https://github.com/ghtz08/mi-monitor-tools/issues)

原型在 MiTV-MFFU1、Android 14、固件 OS3.0.109.0.UFFMAMN 上测试过。应用依赖小米播放器界面与系统诊断输出，其他型号或固件可能不兼容。公开版已做离线测试，尚未在真机上复测待机唤醒和实际掉信号响应时间。

## 安装与授权

准备一台装有 [ADB 工具](https://developer.android.com/tools/releases/platform-tools?hl=zh-cn) 的电脑。ADB 是电脑连接和管理 Android 设备的命令行工具。显示器需允许调试连接并确认电脑授权。请在可信网络中操作，配置完可关闭调试。应用运行期间无需电脑连接、Root 或网络访问。

1. 在[发布页](https://github.com/ghtz08/mi-monitor-tools/releases/tag/v0.1.0)下载 APK、`SHA256SUMS` 和该版本的源码压缩包。解压源码，将前两个文件放到含 `setup.sh` 的目录，在该目录打开 Bash 终端。以下示例使用 Linux。
2. 将示例地址换成显示器实际的调试地址和端口。若已连接，可直接将 `ANDROID_SERIAL` 设为 `adb devices` 第一列的设备编号，跳过连接命令。

```bash
sha256sum -c SHA256SUMS
export ANDROID_SERIAL='192.0.2.10:5555'
adb connect "$ANDROID_SERIAL"
adb devices
bash setup.sh install MiAutoInput-v0.1.0.apk
```

校验失败请停止安装。设备状态应为 `device`。脚本会核对型号。本次重新发布沿用原项目 0.6 的签名，支持从该签名的 0.6 版覆盖升级。首次上传的 GitHub v0.1.0 使用了另一把密钥。已安装首次上传版或其他签名版本的用户如需换用本版，须先卸载旧版，设置和授权会被清除。

3. 让显示器停留在有画面的 HDMI 1，执行以下命令。每条命令都应单独检查结果。

```bash
bash setup.sh diagnostics
bash setup.sh check
bash setup.sh background
```

| 命令 | 作用 |
| --- | --- |
| `diagnostics` | 授予系统诊断和使用情况访问权限（DUMP、PACKAGE_USAGE_STATS、GET_USAGE_STATS），用于识别前台应用、播放会话和播放器界面。这些权限能读取较广泛的系统信息。 |
| `check` | 让助手在自己的权限下执行一次只读诊断。HDMI 1 正常播放时，应看到 `foreground=true`、`source=23` 和 `HDMI1`。 |
| `background` | 允许在其他应用上层显示，以便从后台启动播放器切源。助手本身不绘制浮窗。 |

如果诊断失败，请先排查权限和固件兼容性，保持自动切换关闭。部分固件可能拒绝授权。

## 使用方法

从显示器应用列表打开「输入源助手」，用遥控器方向键和确认键选择接口、顺序及等待时间，然后勾选「自动切换」。首次试用请避开重要工作。

- **正常播放时**，即使其他设备上线，助手也不会抢占当前画面。屏幕亮起且小米外部播放器在前台时才检测。助手根据界面的无信号提示和遮罩判断，无法直接确认硬件信号。
- **播放中掉信号**默认等待 3 秒。刚进入播放器或刚切换接口时默认等待 20 秒。采样和播放器启动还会增加耗时。状态不明或会话冲突时不会切换。
- **搜索顺序**默认为 HDMI 1 → HDMI 2 → DP，循环尝试已连接且勾选的接口。全部失败后只回原接口一次。待机设备也可能被识别为已连接。
- **开机自启**默认勾选，仅在总开关开启时生效。普通前台服务可能被系统后台策略停止。
- **可选的窗口通知**可通过「打开系统无障碍设置」启用输入源助手，保留已有服务。它只订阅小米播放器窗口状态变化，不请求读取窗口内容、手势或按键的权限，仍需诊断授权。在同一设置页可关闭。

## 排查与卸载

- 没有切换时，先看应用内的「最近运行记录」，再用 `bash setup.sh check` 复核。开机后可等待两分钟，不打开助手，运行 `bash setup.sh status` 查看进程和日志。
- 使用窗口通知时，可运行 `bash verify-wake.sh 120` 等待设备恢复连接并检查系统绑定。脚本不会主动唤醒显示器。绑定成功后仍需核对日志和实际画面。
- 关闭「自动切换」即可停用。紧急停止用 `bash setup.sh stop`。若要彻底移除应用及其设置，执行 `adb -s "$ANDROID_SERIAL" uninstall local.mi.autoinput`。
- 反馈问题时请注明型号、固件、接线和复现步骤，删除网络地址、设备编号等私人信息。

## 进一步了解

- [故障排查](docs/troubleshooting.md) · 看懂诊断结果，区分开机自启和深度待机恢复。
- [运行原理](docs/architecture.md) · 了解为什么接线不代表有画面，以及助手什么时候会停止搜索。
- [测试记录与复测清单](docs/testing.md) · 查看原型实测结果、公开回放样本和待验证场景。
- [性能对比与复测](docs/performance.md) · 查看稳定播放时的历史开销和测量步骤。
- [运行时 Root 研究](unlock/docs/README.md) · 同一设备的独立研究资料与交接文档，不属于应用功能，操作前先读其接手规则。

## 从源码构建

需要 Bash、JDK 17 或更高版本、Python 3、Kotlin 命令行编译器（支持 2.2 语言版本）、Android SDK 平台 36 和 Build Tools 36.0.0。设置 `ANDROID_HOME` 指向 SDK，默认使用 `~/.android/sdk`。未安装独立编译器时，脚本也能使用本机已有的 Gradle 9.6.1 编译器和 Kotlin 2.2.10 标准库缓存。

```bash
bash build.sh test
bash build.sh
bash setup.sh install
```

前两步无需连接设备。最后一步会安装 `build/MiAutoInput.apk`，需先指定设备。未配置签名时，普通构建使用本机生成的测试密钥，无法直接覆盖发布版。配置签名后，开发和正式构建使用同一密钥。开发与发布流程见 [AGENTS.md](AGENTS.md)。

## 许可

版权所有 © 2026 ghtz08。本项目按 [GNU Affero 通用公共许可证第 3 版](LICENSE)（仅第 3 版，`AGPL-3.0-only`）授权，不提供担保。许可条款以英文原文为准。项目与小米及 REDMI 无官方关联。
