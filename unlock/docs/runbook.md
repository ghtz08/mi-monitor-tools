# 运行时 Root 执行手册

本手册不是自动执行脚本。按阶段推进，每阶段结束更新
[校验结果](validation-results.md)。本文件的命令示例只读；没有任何
`install/reboot/写分区`命令被预先授权。

## 阶段 0：读规则与确认现状

1. 读 [AGENTS.md](../AGENTS.md)、本页、[技术研究](runtime-root-research.md) 和
   [风险与回退](risk-and-rollback.md)。
2. 看 [校验结果](validation-results.md) 的当前状态。当前目标为**持久化 Root**：
   开机后由设备自身恢复 Permissive、`u:r:init:s0` UID 0 并自动启用 ADB 远程
   （TCP 5555）。若已有其它会话追加结果，从最新状态接手，不重复已经失败的操作。
3. 主机侧原始设备标识只进受限原始日志；docs 中只写脱敏字段。

## 阶段 A：文档校验（只读本地）

在仓库根目录运行（使用本机已验证的 Python）：

```powershell
& 'D:\Programs\Python\venv\py314\Scripts\python.exe' 'tools\validate_docs.py'
```

通过条件：必交文档存在、所有本地 Markdown 相对链接存在、evidence 的 SHA-256
清单匹配、隔离镜像哈希与来源记录匹配、docs/AGENTS 未含禁止的出现于原始证据中的
标识。把输出摘要追加到校验结果。脚本只访问本机文件，不调用 ADB。

## 阶段 B：只读预检（无需确认，但不能改变设备）

先用结构化的少量属性核对，不把整份 getprop 输出贴到 docs：

```powershell
$adb = 'C:\Users\TanZhou\AppData\Local\Microsoft\WinGet\Packages\Google.PlatformTools_Microsoft.Winget.Source_8wekyb3d8bbwe\platform-tools\adb.exe'
& $adb -s 10.1.0.22:5555 get-state
& $adb -s 10.1.0.22:5555 shell 'id; getenforce; uname -a; getconf PAGE_SIZE'
& $adb -s 10.1.0.22:5555 shell 'getprop ro.product.model; getprop ro.product.device; getprop ro.hardware; getprop ro.build.version.incremental; getprop ro.build.date; getprop ro.boot.slot_suffix; getprop ro.boot.vbmeta.device_state; getprop ro.boot.verifiedbootstate; getprop sys.boot_completed'
& $adb -s 10.1.0.22:5555 shell 'cat /proc/sys/kernel/random/boot_id; cat /proc/uptime'
```

记录主机 UTC 时间、上一次原始 boot identity（只在受限日志中）、当前 uptime 是否
连续增加。若设备重启、构建/槽位/锁状态变化或 ADB 目标变成 unauthorized/offline：
这轮不开始活动阶段。重新核对[基线](device-baseline.md)，有实质差异等待用户决策。

只读候选入口检查（根据届时选的路线，不是全部必须）：

```powershell
& $adb -s 10.1.0.22:5555 shell 'service list | grep -i ipsec || true'
& $adb -s 10.1.0.22:5555 shell 'ls -l /system/lib64/libc++.so /system/lib64/libbase.so /apex/com.android.runtime/bin/crash_dump64 2>&1'
& $adb -s 10.1.0.22:5555 shell 'pm path com.mi.bluetooth'
```

不要读取 `/proc/utopia_mdb/xc`，不要 `adb pull /dev/block/...` 作为本阶段备份，不要
尝试读取/打印真实蓝牙 MAC。记录已安装 package 的基线仅用于事后识别本次安装物。

### 候选材料准备

- 选固定版本的上游 DFRoot 4.7，保存 commit、许可证、构建命令与产物 SHA-256。
  现有主机 SDK/NDK 可用，但缺 Android CMake 和 Podman/DDK；不要静默安装大型依赖
  或切换到不明二进制，先记录缺项。
- 阶段 B 已确认：官方 v4.7 tag 是 `49e992e…`，它只走 `libc++.so` hook；早先的
  `research/DFRoot` master `7a6513a…` 有额外 `libbase.so` 回退，不能混称。官方
  v4.7 原包 `bootstrap.c` 会先对保护块设备调用 `BLKROSET`，所以**原包暂不安装**。
  下一步若继续，应先在独立副本去掉此调用、禁止软重启，审查 `libksud` 的持久写入，
  再产生有来源/哈希的自建运行时变体或取得用户对该行为的明确同意。
- 若只能试上游正式 release：核对项目正式仓库、tag、资产名称、发布时间和摘要，
  放本机隔离目录，确认它未被来源不明者替换。下载不等于获准安装。
- 若必须自己改代码，复制到 `work/runtime-root/` 新工作副本，保留 `research/`
  原样。用 diff 记录最小改动和离线测试，不在上游 clone 内提交。
- 根据源码列出它实际会写的路径、模块/守护进程、是否启用 Start on Boot/自启。
  若发现它会写持久模块/自动恢复，而当前只允许运行时，删掉对应分支或停止该候选，
  不能把“安装后才处理”当默认。

### 当前 109 最小变体（attempt 2 已成功；清理待确认）

阶段 B2 的 attempt 1（`LogMessageD1Ev` 目标）安装并启动一次后 hook 超时，没有取得
Root。attempt 2 把目标改为 `ShouldLog`，已按用户确认更新安装并启动一次，**在当前
开机内成功取得 UID 0**：设备回环 shell 返回 `uid=0`、`context=u:r:shell:s0`、
Enforcing、全能力、同一 `boot_id`；普通 ADB 仍为 UID 2000/Enforcing。详情见
[109 最小变体](runtime-root-minimal-109.md) 和
[attempt 2 STATUS](../work/runtime-root/experiment-109/attempts/attempt-2/STATUS.md)。
当前停在清理确认前：设备回环 root shell 监听者、主机 ADB forward、`/dev/df` 和已安装
的 `df.rootmin` versionCode 2 仍保留。

以下是已经执行的 attempt 2 操作记录，供追溯，不要重复执行；任何重试或清理都需要
新的用户确认：

1. `adb -s 10.1.0.22:5555 install -r` attempt 2 的 APK，确认包更新到 versionCode 2、
   只有一个 Activity、没有 receiver/service/开机广播；
2. 手动 `am start -n df.rootmin/.MainActivity` 一次，让应用完成页缓存写入、触发和
   libbase 恢复；
3. 若应用日志显示 `cleanup verified` 且 `/dev/df` 出现，复用或设置主机
   `adb -s 10.1.0.22:5555 forward tcp:2323 tcp:2323`，通过设备回环执行只读
   `id`/`getenforce`/`/proc/self/attr/current`/`boot_id`/uptime 验证；
4. 取得 UID 0 后立即停止，保留通道并等待用户决定清理，不启用 BootReceiver、不做
   持久化、不改 SELinux、不开始加载模块。

若 hook 超时、恢复校验失败、ADB 丢失、设备异常或看到非预期域/UID，按阶段 D 停止；
不要自动重试、换偏移或重启。当前已取得成功；清理按阶段 E 另行确认。

## 阶段 C：活动实验（每一步先单独确认）

### C0. 请求确认的内容

向用户说明本次具体安装哪个 APK、来源/哈希/权限；是否会装 SU manager、写
`/data/adb`、加载内核模块或把 SELinux 设为 Permissive；执行后预计当前的 Root
通道和可能的功能影响；能用的清理步骤、失败时为什么要重启；并说明“计划批准不
等于本步确认”。等待回复后再更改设备。

### C1. 安装和触发

- 使用明确目标的 ADB 安装/启动，保存包的路径、签名/哈希、安装返回码；不安装
  LSPosed、Zygisk-Next 或无关模块。检查 APK 没有启用 BootReceiver/后台自启。
- 只手动触发一次最小尝试。所有堆内存/页缓存/内核操作只在当前开启的进程内进行。
  不把 Root 监听暴露在局域网；若实现需要通过 `adb forward` 访问设备回环，先单独
  写清转发端点并同样保存退出时撤销。
- 按[技术研究](runtime-root-research.md)的候选顺序。先记录准备阶段和实际原语日志，
  再观察是否有真实 UID 0 证据。每一步打印/保存预期、返回码和清理动作，不用
  “日志有成功字样”代替实测。

### C2. Root 核验

取得候选特权上下文后，依次只读保存：

- `id`（必须是 `uid=0(root) gid=0(root)`，同时记录 groups）；
- `cat /proc/self/attr/current`、`getenforce`；
- `cat /proc/sys/kernel/random/boot_id` 和 `cat /proc/uptime`；
- 该通道的来源（PID/启动路径/是否经 ADB 转发）、普通 ADB 的 `id -u` 对照；
- 若失败/非 0，记录真实 uid，不把 `Permissive` 当成功。

成功后**到此停下**。不设置开机、不改属性、不给常驻模块授权、不执行 OTA 等。更新
校验结果，并保留正在运行的通道直到用户决定是否清理；若设备异常立即可停止。

### C3. 受控 `su` 入口核验（2026-12-19 已实施）

持久化阶段新增的用户确认组件，不属于单次开机最小变体：

- 从普通 ADB shell（UID 2000）使用 `/data/local/tmp/dfroot/su -c`，或经
  `tools/dfroot-shell.sh` 打开会话后输入 `su`，实际取得 `uid=0` 和
  `u:r:shell:s0`。普通 `adb shell` 的 PATH 不含该目录，不能把“命令找不到”误判为
  服务失败。
- 核对 `/data/local/tmp/dfroot` 的 root 所有权、客户端 0755/非 setuid、服务 0700、
  套接字为 Unix 域、`dfrootd` 位于 `u:r:init:s0`，以及旧的 2323 监听已消失。
- 新 boot 上确认 bootstrap 重新安装/校验 `su` 与 `dfrootd`；白名单为 root 所有
  0600，修改后立即生效。非 shell UID 的拒绝必须在有合适测试进程时实测，不能只凭
  配置推断为“本机已验证”。
- 服务出错时只停止自己启动的服务并报告；不自动启用 2323 回退，不把客户端放进
  `/system` 或修改 adbd 环境来绕过 PATH 限制，除非另行说明风险并取得确认。

## 阶段 D：失败处理

1. 保存主机已收到的完整原始日志与最后的设备可读基线；脱敏后只把摘要写入 docs。
2. 若工具支持清理且仍在运行，允许它只恢复自己写过的页缓存；不要自行盲写未知
   地址补偿。记录清理返回码，不能预设有返回就恢复成功。
3. 如果 ADB 丢失/设备卡住，停止继续命令；等用户在现场观察并明确确认是否普通重启。
4. 重启后仅做只读检查。若未恢复 Enforcing/UID2000，不继续尝试，不刷机；向用户
   报告当前不确定性和可能的官方售后路径。
5. 失败日志分析只针对当前轮定位出的点。不要在未离线验证前直接换偏移、再试其它
   SU manager 或跳到 `bt-wakeuprc` 高风险分支。更新[校验结果](validation-results.md)
   记录失败事实和停止理由。

## 阶段 E：撤销与清理（需再次确认）

- 先关闭本次自己启动的 Root 服务/监听/转发，保留普通 ADB；记录仍在的设备残留。
- 经确认卸载本次测试 APK，只删本次专属临时文件。不清理 `/data/adb` 全目录、cache、
  metadata、userdata、持久或厂商分区。
- 需要重启清除页缓存/内核内存/SELinux 状态时，等单独确认；重启后只读核对 UID 2000、
  Enforcing、locked/green、构建/槽位未变，以及用户现场确认基本显示/输入正常。
- 将清理动作、实际结果、不能确认的残留和后续建议写入
  [校验结果](validation-results.md)。不要把未执行的清理写成已完成。

## 日志最小字段

每个活动日志文件名带 UTC 时间和阶段；至少记录：开始/结束时间、目标选择器、
构建/内核/槽位/锁状态哈希或明文（非秘密）、`boot_id`（只进受限原始日志）、
`uid`/`cap`/SELinux、输入材料 commit 和产物 SHA-256、实际命令/参数（密钥等非必要
敏感值遮蔽）、退出码、前几个验证字节或长度、清理返回码、`boot_id` 是否变化、
`docs/validation-results.md` 的追加条目。不要长期保存无必要的设备标识、真实 MAC 或
可复用密钥。
