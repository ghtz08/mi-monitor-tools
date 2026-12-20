# 校验结果

最后更新：2026-12-20 01:12（Asia/Shanghai）

> 原始日志与 evidence 文件未随知识库保留；本页保留实测结论、产物 SHA-256 与关键步骤。

## 当前状态（2026-12-20 01:12，受控 SELinux 域与 Enforcing 已跨重启验证）

- bootstrap v15（SHA-256 `0104c9887e0dc211610d2f14a6f4344459d0b09572a1907f66dff2a6aa63d78d`）
  已部署，v14 备份为 `/data/user_de/0/df.rootmin/boot.v14`。v15 内置自编译策略
  `dfroot-policy.bin`（SHA-256 `dc98655eda96da62c4a4093ce36ba522eab07feff80df464b8619a22fce79a68`），
  增加 `dfrootd`、`dfroot_su` 两个自定义域以及 `dfrootd_exec`、`dfroot_client_exec`、
  `dfroot_socket` 类型。`init`、`dfrootd`、`dfroot_su` 为 per-domain permissive；
  普通应用和系统服务保持原厂策略并在全局 Enforcing 下受限。
- v15 每次开机在取得 root 后把策略加载到内存、给 `su`/`dfrootd`/套接字打标签、启动
  `dfrootd --trusted`，子 shell 切到 `u:r:dfroot_su:s0`。根拥有的
  `/data/local/tmp/dfroot/enforce`（0600，内容 `1
`）存在时，在 ADB 监听和套接字
  就绪后写入 Enforcing；标志不存在时保持 Permissive。
- 2026-12-20 01:10 左右完成一次由 ADB 发起重启验证。新 boot 自动恢复 ADB；v15 日志
  记录策略加载、`trusted domains ready`、`selinux enforcing enabled`。最终
  `getenforce=Enforcing`，普通 ADB 仍为 UID 2000；`su -c id` 返回 UID 0、上下文
  `u:r:dfroot_su:s0`；`dfrootd` 位于 `u:r:dfrootd:s0`；2323 监听不存在；基本系统进程
  （zygote、surfaceflinger、system_server）运行；从 permissive 根域尝试以
  `u:r:untrusted_app:s0` 执行客户端被拒绝（`Permission denied`）。
- **限制与未验证项**：内核页缓存/模块漏洞本身没有被修复，Enforcing 只限制 SELinux
  访问路径；开机过程中在漏洞取得 root 到 bootstrap 重新切 Enforcing 之间存在未计量的
  临时 Permissive 窗口；策略只在内存中每次加载，不修改任何分区；断电冷启动未在本阶段
  复验。临时测试目录与测试进程已清理。详细日志见
  v15 持久化 Enforcing 验证、
  Enforcing 测试
  和 离线准备。

## 2026-12-19 23:10 状态（历史，已部署受控 `su` 入口）

- 新增并部署 bootstrap v14（SHA-256 `84e1d582db0245e53ccf39034086bd020dfaa2f7b5d5f4fb1a88b1ee0ea0b101`）。
  bootstrap 在 init 域安装 root 拥有的 `/data/local/tmp/dfroot/su`（0755，非 setuid）和
  `dfrootd`（0700），以 Unix 域套接字提供 root 请求服务；`dfrootd` 运行在
  `u:r:init:s0`，每次执行请求的子 shell 必须切换到 `u:r:shell:s0`。授权为 UID 0/2000
  加 root 拥有的 `allow.uids`（0600）白名单，无图形授权。旧 v13 文件保留为
  `/data/user_de/0/df.rootmin/boot.v13`。
- 23:08（Asia/Shanghai）经用户确认执行 `adb -s 10.1.0.22:5555 reboot`。设备一度离线后
  在新 boot 自动恢复 ADB，无需人工开启；新 boot 上普通 ADB 仍为 UID 2000，SELinux
  为 Permissive，`/dev/df4`、`/dev/df_boot` 存在。v14 自动生成 `su`/`dfrootd`/套接字，
  `dfrootd` 进程位于 `u:r:init:s0` 并由 bootstrap 看护；`/data/local/tmp/dfroot/su -c id`
  返回 `uid=0(root) gid=0(root)`、`context=u:r:shell:s0`，`HOME=/`，未传入调用者的
  `LD_PRELOAD`/`ENV`。`tools/dfroot-shell.sh` 打开的 ADB shell 中输入 `su` 得到 root
  prompt 并正常退出。2323 监听在新 boot 上不存在。
- 普通 `adb shell` 的 PATH 仍不含 `/data/local/tmp/dfroot`；该场景必须使用
  `tools/dfroot-shell.sh` 或完整路径。白名单拒绝逻辑已由主机侧测试验证，设备上没有
  可调试应用或 UID 切换工具，未对非 shell UID 做本机实测。
- 本次只验证了一次 ADB 发起重启；断电/冷启动仍未验证，不得写成已通过。设备分区、
  `/system`、Bootloader 均未改动。详细日志见
  v14 持久化重启记录
  与 独立测试记录。

## 2026-12-19 21:30 状态（历史，目标更新为持久化 Root）

- 用户确认当前目标已更新为**持久化 Root**：开机后由设备自身恢复 SELinux Permissive
  与 `u:r:init:s0` 的 UID 0 root，并自动启用 ADB 远程（TCP 5555），无需人工打开 ADB
  或手动启动应用。`AGENTS.md`、`docs/README.md`、本页和风险/研究说明已同步该范围。
- 实现状态（文档记录的本机实测，最近一次为 2026-12-19 18:58）：`df.rootmin` APK v13
  在一次 ADB 发起的重启后，自动尝试第 3 次成功，得到 Permissive、shell 域 UID 0、
  init 域 UID 0，v13 bootstrap 在 init 域写入 ADB 属性成功，ADB 在无人工开启时自动
  可用。仍属**一次 ADB 重启验证；断电冷启动未验证**。
- 21:30 本轮仅做本地文件与文档校验：`python3 tools/validate_docs.py` 退出码 0
  （`VALIDATION PASS`，10 个 Markdown、249 个本地链接、41 个证据哈希、脱敏扫描
  PASS）。本轮设备未连接（沙箱网络不可达 `10.1.0.22:5555`），未读取或改变设备状态。
- 仓库初始化与首次提交：`evidence/` 与 `work/runtime-root/logs/` 已脱敏（序列号、
  装配号/did、MAC、SSID、原始 `boot_id`、主机用户名替换为占位符，evidence 清单已
  重算）；未脱敏原件仅保存在本地忽略目录 `.local-raw/`。大型第三方/提取二进制
  不入库；`tools/validate_docs.py` 对缺失的被忽略大文件只记录 note，存在时仍校验
  大小与 SHA-256。

## 2026-12-19 18:58 状态（历史）

- 18:52 在用户确认后安装 APK v13（`versionCode=13`、`versionName=1.3-boot`），
  `adb install -r` 成功，签名与 v12 相同，数据与现有 bootstrap 保留。安装后
  NotificationListener 已绑定，`cmd jobscheduler get-job-state --user 0 df.rootmin 1091`
  返回 `waiting`；当时 SELinux 仍为 Permissive、`/dev/df4` 仍存在。
- 18:53:24 发起重启；新 boot identity 已确认变化。18:54:04 新 boot 上 ADB
  已自动可用：`adbd=running`、`service.adb.tcp.port=5555`、
  `persist.adb.tcp.port=5555`、`sys.usb.config=adb`、`adb_enabled=1`。重启后
  没有人工开启 ADB，也没有人工启动应用。
- 自动 Root 重试按新逻辑生效：日志显示第 1 次尝试在 18:54:01 于
  `read vendor at 0x1ae0 failed` 后退出 `native exit=2`；第 2 次在 18:54:34 于
  `vendor LKM verification failed at 0x2870` 后退出；第 3 次从 18:55:07 开始，
  18:55:11 出现 `/dev/df4`，18:55:12 出现 `/dev/df_boot`，cleanup verified，
  18:55:13 `native exit=0`，日志记录 `root marker present after attempt 3`。
- 18:58 最终只读复核：SELinux **Permissive**；普通 ADB 仍为 UID 2000；
  root shell 为 UID 0、`u:r:shell:s0`；`runcon u:r:init:s0` 得到 UID 0、
  `u:r:init:s0`、`CapEff=000001ffffffffff`；`/dev/df4`、`/dev/df_boot`、
  `/dev/df_adb` 存在；APK 为 v13，NotificationListener 已授权，JobScheduler
  任务 1091 为 `waiting`。v13 bootstrap 的 `adbd-watchdog.log` 记录
  `context=u:r:init:s0`、六项 `setprop ... rc=0` 和
  `adbd listener detected on TCP 5555`。
- 主机验证脚本在 18:57:57 完成 Root 检测；期间一次并行只读诊断短暂移除了主机侧
  2323 端口转发，补回后脚本确认成功。设备本身在 18:55:13 已完成自动恢复，且
  18:56:44 的直接检查已看到 Permissive 和 Root 进程；这只是主机观察时序问题，
  不影响 ADB 自动上线。证据：
  APK v13 安装记录、
  安装后状态、
  完整重启与重试日志
  和最终状态检查。
- 本次验证覆盖一次由 ADB 发起的内核重启；尚未重复验证断电冷启动。
  Bootloader、启动镜像和系统分区未修改。

## 2026-12-19 18:38 状态（历史）

- 18:16 用户手动打开 ADB 后恢复连接。18:17 只读检查确认设备为
  `MiTV-MFFU1` / `OS3.0.109.0.UFFMAMN`；当前 boot identity 与 17:24 记录的
  不同，uptime 约 13 分钟，确认又完成了一次内核重启。SELinux 为 **Enforcing**，
  普通 ADB 仍为 UID 2000；`df.rootmin` 仍为 v12、`stopped=false`，
  NotificationListener 已授权并绑定。
- 这次新 boot 中 `/dev/df`、`/dev/df4`、`/dev/df_boot`、`/dev/df_adb`、
  `/dev/dfw` 均不存在，`127.0.0.1:2323` 无 root 监听；手动开启前 TCP 5555
  也未监听。因此本次开机自动 Root 和自动 ADB 都未恢复，v13 bootstrap 的
  ADB 修复没有获得正常开机路径验证。
- 18:22 只读事件日志显示：18:04:30.827 系统发出
  `android.intent.action.BOOT_COMPLETED`；18:04:31.227 `df.rootmin` 因
  `RecoveryListener` service 启动；18:04:32.057 其原生子进程 `libdfroot.so`
  （PID 2434）启动，并产生 `tests` 目录的 SELinux search 拒绝记录。到 18:22
  已无该原生子进程或自定义线程存活。没有 `/dev/df4` 标记，说明提权路径没有
  到达 init hook，因而 v13 bootstrap 没有被执行；本次失败发生在它之前。
- 本次启动在 18:04:32 之后没有保留下来应用原生日志：主日志缓冲区的最早记录
  已是 18:04:59，启动阶段的 `dfrootmin` 标签日志被 hwcomposer 高频日志覆盖。
  因此具体失败点（例如 `patch_helper`、vendor patch 或 hook 触发）尚不能确定，
  不能只凭 `tests` 的 AVC 拒绝断定原因。
- 18:22 `cmd jobscheduler get-job-state --user 0 df.rootmin 1091` 返回
  `Could not find job 1091`，`dumpsys jobscheduler` 中也没有该任务。本次没有
  找到 JobScheduler 周期重试；BootReceiver 是否收到广播无法从现有记录单独确认，
  但 NLS 启动路径是确定的。下一步需要一次受控手动重试，同时保存完整原生日志，
  才能确定提权失败是暂时性竞态还是代码问题；该手动重试尚未执行，需要用户确认。
  记录见
  本次启动状态、
  事件日志、
  任务调度器导出
  和广播历史导出。
- 18:35 经用户明确确认执行受控手动重试：主机先采集 `dfrootmin` tag 的 logcat，
  再用 `am start -W -n df.rootmin/.MainActivity` 启动应用。本次完整日志显示
  crash_dump helper、vendor LKM 页缓存和 libbase hook 均成功；18:35:56 出现
  `/dev/df4`，18:35:57 出现 `/dev/df_boot`，18:35:58 cleanup verified，
  native exit=0。设备随后为 SELinux **Permissive**，root shell 为 UID 0、
  `u:r:shell:s0`，`runcon u:r:init:s0` 得到 UID 0、`u:r:init:s0` 和
  `CapEff=000001ffffffffff`。
- v13 bootstrap 的普通启动路径在本次重试后获得验证：
  `/data/user_de/0/df.rootmin/adbd-watchdog.log` 显示
  `context=u:r:init:s0`、六项 `setprop ... rc=0` 和
  `adbd listener detected on TCP 5555`；`/dev/df_adb` 已创建。由此确认 v13
  的 init 域 ADB 属性写入有效；18:04 开机失败发生在 exploit 到达 `/dev/df4`
  之前，而这次手动重试成功，说明**启动阶段缺少失败后的自动重试**是当前主要问题。
  原始证据：
  受控重试日志、
  Root 通道与 v13 状态日志
  和重试后状态。
- 18:37 已本地构建重试修复版 APK v13，SHA-256
  `63e599db0bfa0036849a94b7c1dfde77be49178f437cbfce4e0077b726d58b13`：
  `RecoveryListener` 在 NLS 连接后最多尝试 4 次（失败间隔 30 秒），并注册
  JobScheduler 任务 1091；检测 `/dev/df4` 后停止重试；`MainActivity` 也使用
  `BootReceiver.acquire()` 防止人工启动与后台重试并发。APK 签名与 v12 相同，
  版本为 `versionCode=13` / `versionName=1.3-boot`。**尚未安装或重启验证**。
  构建与源码哈希见
  v13 APK 构建原始记录。

## 2026-12-19 18:12 状态（历史，较早一次断电重启及 v13 安装）

- 用户报告断电重启并手动打开 ADB 后，只读复核确认：当前 boot identity 的哈希与
  2026-12-18 18:12 记录不同，设备已发生内核重启；ADB 在线，普通 ADB 仍为
  UID 2000、`u:r:shell:s0`，`sys.boot_completed=1`。
- 本次启动后 Root 自动恢复成功：`/dev/df4`、`/dev/df_boot` 标记时间为 12:45，
  `df.rootmin` 进程和根监听在用户手动打开 ADB 之前已存在；当前 SELinux
  **Permissive**；根 shell 为 UID 0、`u:r:shell:s0`，`runcon u:r:init:s0` 返回
  UID 0、`u:r:init:s0` 和 `CapEff=000001ffffffffff`。包为 v12、`stopped=false`，
  NotificationListener 已授权且已绑定，JobScheduler 中存在 df.rootmin 任务。
- **本次发现“开机自动启用 ADB”未完成**：根 listener 的 bootstrap 以 shell 域
  运行，其 `setprop service.adb.tcp.port`、`setprop ctl.restart adbd` 等命令反复
  被属性服务拒绝；logcat 显示 `scontext=u:r:shell:s0` 的 `avc: denied { set }`
  且 `permissive=0`，返回 `Unable to set property ... error code: 0x20`。当前
  ADB 可用是用户手动开启的结果；`/dev/df_adb` 会被失败循环里的 `touch` 更新，
  不能单独证明 ADB 已自动启用。全局 Permissive 并未让这些 setprop 成功。
- 根 listener 的 3 秒看护循环仍在运行并持续尝试重启 adbd/写属性；未修改设备状态。
  原始记录：
  只读状态、
  root/init 域探测、
  恢复与 ADB 日志。
- 12-18 记录中的“ADB 可用”不等于已验证“ADB 由设备自动启用”；本次断电冷启动
  暴露了 ADB 启用路径的问题。
- 17:28 已离线准备 bootstrap v13，SHA-256
  `662acf8d20d218f8ce805ad2d3937d876872af3324c4b59d5be43e0c79fa984d`：
  入口通过 `/system/bin/runcon u:r:init:s0` 重新执行自身，在 init 域直接调用
  `__system_property_set` 设置 ADB 属性；看护同时检查 `/proc/net/tcp` 与
  `/proc/net/tcp6` 的 5555 监听；root shell 仍以 shell 域提供
  `127.0.0.1:2323`。离线策略核对确认 `init` 可写 `property_type`，而 init 执行
  `toolbox_exec` 会切换到 toolbox。v13 还提供不启动服务的 `--probe` 诊断模式和
  `/data/user_de/0/df.rootmin/adbd-watchdog.log` 状态记录；原始记录见
  v13 离线构建与策略核对。
- 18:03 在用户确认后已把 v13 推送到设备并替换
  `/data/user_de/0/df.rootmin/boot`；旧版已备份为同目录 `boot.v10`（哈希与上项
  v10 相同），APK 仍为 v12。通过现有 root shell 执行的 `boot --probe` 返回
  `context=u:r:init:s0`、`setprop service.adb.tcp.port=5555 rc=0`；记录见
  安装与探测。
- 18:04 发起获得确认的重启，设备随即不可再读取 shell；重启后自动 ADB/Root 的
  结果尚待新 boot 身份确认。旧 helper 已保留作回退。
- 18:11 用户确认显示器处于唤醒状态且没有手动打开 ADB；主机检查仍为 ADB
  unavailable、TCP 5555 关闭。此时距重启约 7.5 分钟，本次 **ADB 自动启用未成功**，
  新 boot 身份尚未通过 ADB 确认。自动观察已停止，避免把后续人工开启 ADB 误记为
  自动成功；需要用户手动打开 ADB 后读取设备日志定位原因。记录见
  重启观察原始日志。

## 2026-12-18 16:26 状态（历史）

- v12 的开机自动恢复已在 12:44 启动的同一 boot 中验证：`NotificationListenerService`
  在 12:45:14 自动触发第一次尝试，vendor patch 在 `splice 24 expected 40` 处失败；
  12:46:04 自动触发第二次，vendor patch 在 12:46:05 后暂停。设备随后挂起/离线约
  3.6 小时；16:25 恢复后，同一进程继续完成 vendor patch（16:25:05）、
  `/dev/df4`（16:25:09）、`/dev/df_boot`（16:25:11），并在 16:25:12 使 SELinux
  变为 Permissive、root shell 可用、native exit=0。
- 主机 grace monitor 在 `sys.boot_completed=1` 时先发现 root shell 已经存在
  （16:25:12），之后才启动 watchdog/finalize；它没有先启动 Activity。因此这次
  root/ADB 来自设备自身的开机自动触发，而不是主机手动启动应用。
- 16:25:49 复核：ADB 可用，SELinux **Permissive**；普通 ADB 仍 UID 2000；root
  shell 为 UID 0、`u:r:shell:s0`；`runcon u:r:init:s0` 返回 UID 0、
  `u:r:init:s0`；包 v12、`stopped=false`；NotificationListener 已授权；
  JobScheduler ID 1091 已持久化；`/dev/df4`、`/dev/df_boot`、`/dev/df_adb`、
  `/dev/dfw` 存在。
- 注意：本次开机过程中设备进入系统挂起，导致恢复延迟到唤醒后完成；若设备保持
  唤醒，按日志中的流程应在数秒内完成。当前没有额外的持久化/SU manager；
  Bootloader 仍 locked；未重启、未清理。

## 2026-12-18 12:52 状态（历史）

- 11:58 用户打开 ADB 调试后访问恢复。11:50 boot 上已有 `/dev/df3` marker、无
  `/dev/df_boot` 且仍为 Enforcing；v10 的 boot payload 已触发但 bootstrap 未完成。
  安装 v11 后，`MY_PACKAGE_REPLACED` receiver 与 Activity 双触发恢复 Permissive/root，
  出现 `/dev/df4`、`/dev/df_boot`、`/dev/df_adb`，root shell 为 UID 0。
- v11 改为先 patch crash_dump/vendor，再安装 libbase hook；v12 进一步在清理前等待
  `/dev/df_boot`。v12 的包替换触发实测成功：Permissive、marker 与 bootstrap 均出现，
  日志显示 hook 后约 50ms bootstrap marker 出现；root shell UID 0。
- 12:44:55 对 v12 执行重启测试；12:45:17 短暂出现 ADB device，随后丢失，未观察到
  `boot_completed=1`，12:47 起设备 ping 不可达。**v12 开机自动恢复仍未验证成功**，
  设备当前是否关机、待机或启动异常尚未确认。
- 当前没有 ADB/设备访问；主机观测脚本等待设备重新上线，需要用户重新上电并保持开机。
- 截至 13:05 设备仍 ping 不可达，等待超过 10 分钟；goal 将因需要物理上电而标记
  blocked。v12 已安装并手动触发验证成功，但“重启后自动恢复”仍未取得设备证据。

## 2026-12-18 11:54 状态（历史）

- 11:46 设备重新上电（仍是同一个 boot）。设备重新可达后，普通 ADB 看到 v9 应用
  `stopped=true`、SELinux Enforcing、无 marker。主机恢复监视器启动 MainActivity
  后恢复 Permissive 和 init 域 root；finalize 随后安装 v10、更新 v10 bootstrap、
  授予 NotificationListener 并调度 JobScheduler，应用变为 `stopped=false`。
- 11:49:58 再次重启；重启后 ADB 仅在 11:50:37–11:50:46 短暂出现，`boot_completed`
  尚未变为 1，随后 TCP 5555 关闭。之后设备 ping 通，但 ADB 不可用，未观察到自动恢复；
  当前 boot 的包状态和 SELinux 状态未知。
- 主机恢复监视器已改为 **ADB 一出现就动作**（不再等待 `boot_completed`），会立即启动
  MainActivity、建立 root shell、启动 adbd 看护并 finalize v10。它正在等待下一次
  重启/上电。
- goal 已从 blocked 恢复为 active；需要再重启一次并让监视器在早期 ADB 窗口接管。
  开机自动恢复仍未验证成功。

## 2026-12-18 01:10 状态（历史）

- 设备已在 01:01 左右重启。重启后 ADB 短暂可连（`sys.boot_completed` 从空变为
  `1`），随后变为 offline，TCP 5555 与 2323 均关闭；设备仍能 ping 通，但
  `adb -s 10.1.0.22:5555` 当前不可用，无法再读取 SELinux、包或 marker。
- 重启后首次只读检查时：普通 ADB 为 UID 2000、Enforcing，`/dev/df3`、
  `/dev/df_boot`、`/dev/dfm0` 均不存在。**开机自动恢复 root/ADB 尚未验证成功**；
  当前 boot 是否为 Permissive、是否存在 init 域 root 无法确认，不能假设仍有效。
- 已安装 versionCode 9 的 boot receiver 变体，bootstrap 位于
  `/data/user_de/0/df.rootmin/boot`。重启前的同一 boot 测试中，显式 BootReceiver
  调用与 shell worker/bootstrap 可用；但 LKM 的 UMH 路径没有执行（`/dev/dfm0` 不
  存在），因此改用 init hook 的 shell worker 启动 ADB 和 root shell。重启后未再观察
  到 BootReceiver 运行结果。
- 停止原因：ADB 丢失。按项目规则已停止；未自动重试、未再次重启、未做清理。恢复
  需要物理重启或 USB ADB 重新建立连接后再继续。
- 01:11 之后设备 ping 也不可达，TCP 5555/2323 仍关闭；主机侧已启动恢复监视脚本
  `work/runtime-root/recover-on-adb.sh` 等待设备重新上电。
- 离线已准备 v10（versionCode 10，含 ADB 看护、额外开机触发、JobScheduler 兜底和
  NotificationListenerService），但**未安装、未验证**；详见 S24。
- 01:11 至 01:20 的三个连续 goal round 中设备均不可达；goal 工具在第三个 round
  标记为 blocked。后台监视脚本仍在等待设备上电，设备重新上电或重新接入 USB ADB
  后需要先 resume/继续验证；不能把开机自动恢复记为成功。

## 2026-12-18 00:40 结果（重启前，历史）

- 阶段：**当前开机内最高用户态权限已取得（本机实测）。** 通过已取得的 DirtyFrag
   页缓存写原语 + crash_dump bridge，把适配的 DFRoot 5.15 LKM 加载到
   `vendor_modprobe`；SELinux 已全局变为 **Permissive**。当前 shell 域 root shell 可
   `runcon u:r:init:s0` 得到 init 域 UID 0。Bootloader 仍 locked，未刷写，无持久化。
- 最终实测：`getenforce=Permissive`、`/sys/fs/selinux/enforce=0`；普通 ADB 仍为
   UID 2000；与基线同一 `boot_id`、未重启；`/dev/df3` 存在；`/proc/modules` 无常驻
   `dfroot`。init 域验证：`runcon u:r:init:s0 /system/bin/sh` 实际返回
   `CTX=u:r:init:s0`、`Uid: 0 0 0 0`。证据见 S19–S21、D21–D22。
- 设备操作：2026-12-18 00:24 安装并启动 v4（失败：App 域打开 vendor 模块被拒）；
   00:30 运行 v6（失败：helper target 未初始化）；00:33 安装并启动 v7（成功）。
   成功后只做只读复核，没有自动重启、清理或添加持久化。
- 当前残留（**未清理，等待用户决定**）：`/vendor/lib/modules/mtk_test_cdev.ko` 前
   13,392 字节页缓存仍为 LKM（应用自动恢复 vendor 文件时读回 0 字节，恢复失败）；
   `/apex/com.android.runtime/bin/crash_dump64` 与 `/system/lib64/libbase.so` 已恢复
   并读回校验；`/dev/df3`、`/dev/df`、已安装的 versionCode 7 应用、现有 2323 回环
   root shell 及主机 ADB forward 仍保留。
- 本阶段不执行 Bootloader/Fastboot 解锁、不刷写分区、不安装 SU manager，也不添加
   开机自启/持久化。详细构建与方法见
   [LKM 目录说明](../work/runtime-root/experiment-109-lkm/README.md)。

## 2026-12-17 23:58 之前的状态（历史）

- 阶段：**当前开机内的运行时 Root 已取得。** 官方 v4.7 原包仍因 `BLKROSET` 和模块
  版本被阻断；attempt 1（`LogMessageD1Ev`）失败，attempt 2（`ShouldLog`）成功，
  当前停在 UID 0 验证后的清理确认前。
- 本机运行时 Root：**已取得（当前开机内，SELinux `u:r:shell:s0`）**。通过设备回环
  root shell 实测 `uid=0(root) gid=0(root)`、`context=u:r:shell:s0`、`Enforcing`、
  `CapPrm/CapEff/CapBnd` 全开、`Seccomp: 0`，并与基线同一 `boot_id`。普通 ADB 仍为
  UID 2000、零有效能力、Enforcing。
- 设备操作：20:56–20:58（Asia/Shanghai）按用户确认安装 attempt 1 并启动一次（失败）；
  21:14 更新安装 attempt 2，21:52 启动一次并成功；没有重启、刷写、改 SELinux/属性、
  加载内核模块或改显示器设置。libbase 页缓存已由应用恢复并读回校验。
- 当前残留（**未清理，等待用户决定**）：设备回环 root shell 监听者
  `toybox nc -s 127.0.0.1 -p 2323 -L /system/bin/sh -l`（PID 14307，PPID 1）、主机
  `adb forward tcp:2323 tcp:2323`、`/dev/df`、已安装的 `df.rootmin` versionCode 2、
  可能仍在运行的 Activity。清理需另行确认。
- attempt 2 结果：21:52:38 检测到 `/dev/df`，21:52:40 `cleanup verified`、native
  exit=0；设备回环 shell 实际返回 UID/GID 0 和上述上下文。普通 ADB 与 libbase 哈希
  在验证后仍与基线一致。
- ADB 远程调试配置（23:09 只读检查，未修改、未重启）：`persist.adb.tcp.port=5555`、
  `service.adb.tcp.port=5555`、`adb_enabled=1`、`init.svc.adbd=running`、
  `sys.usb.config=adb`；`ro.adb.secure=0`。`persist.adb.tcp.port` 已设置，但 adbd
  服务在 init 中是 `disabled`，由 ADB/USB 配置触发启动；是否每次开机自动启动尚未
  做重启后验证。当前 root shell 是 `u:r:shell:s0`/Enforcing，列举
  `/data/property`、`/data/misc/adb` 被拒；未尝试写入。原始记录：
  ADB 配置只读检查。
- 更高权限尝试（23:26，**失败，状态未变**）：从当前 `u:r:shell:s0` root shell 写
  `/sys/fs/selinux/enforce` 返回 `WRITE_RC=1`，随后仍为 `1`/`Enforcing`。logcat
  显示 `avc: denied { setenforce }`，来源 `scontext=u:r:shell:s0`、目标
  `tcontext=u:object_r:kernel:s0`、`tclass=security`。因此当前 shell 域仅有
  `selinuxfs` 文件写权限不足以关闭 enforcing，还需要 `security:setenforce` 权限；
  未取得 Permissive 或 init 域 shell，未安装新包、未改配置、未重启。证据：
  enforce 写入测试、
  AVC 与状态复核。
- 更高权限离线路线（23:38，**仅离线，未安装**）：为避免再次做无效设备尝试，先构建了
  init 域 shell 候选 v3，随后做静态策略复核。结果：当前 policy 中没有任何域获得
  `security:setenforce`；init 不能以 `execute_no_trans` 直接 exec
  `/system/bin/sh`（`neverallow init file_type (file (execute_no_trans))`），也没有
  `typetransition init shell_exec process shell`。因此 `ShouldLog` hook 虽在 init
  上下文执行，仍不能派生出 init 域交互 shell；它只能在那段代码运行期间做脚本化的
  init 域动作。候选 APK 未安装、未触发。详情：
  [init 域 shell 离线候选](../work/runtime-root/experiment-109-init/README.md)。
- 另一条离线候选（23:55，**未加载模块**）：取官方 DFRoot v4.7 的
  `android14-5.15` LKM，只把 `.modinfo` 的 vermagic 从 `5.15.202-dirty` 改为本机
  `5.15.148-android14-11-g37010446f523`；产出模块 SHA-256
  `5c875994e8586a9729c26551e9ef5cb4f09c3ea5676e3786c75c08471cbc1dfc`。
  尚未验证 GKI/CFI/符号保护兼容性，未安装 APK、未通过 insmod 加载、未重启。
  详情：[LKM 离线候选](../work/runtime-root/experiment-109-lkm/README.md)。
- 23:54 已构建 LKM 加载变体 v4（`DFRootMin-109-lkm-v4.apk`，versionCode 4），
  仍**未安装、未触发、未加载模块**。APK SHA-256
  `e3c5a40b93f762e4341127c27086a3d820ff9cff3d4686603ead8751414c58ed`；
  native 会在触发前把 `/vendor/lib/modules/mtk_test_cdev.ko` 页缓存替换为适配后的
  LKM，init hook 子进程以 `vendor_modprobe` 执行 insmod；当前只在离线完成构建和
  静态检查，尚未验证 GKI/CFI/符号保护兼容性。
- 官方 v4.7 原包的阻断仍然成立：`bootstrap.c` 会先对 `_a`/`_b` 块设备（含保护分区）
  调用 `BLKROSET`，且其内嵌 `android14-5.15` 模块的 `vermagic` 与本机 5.15.148 不符。
  官方原包**未安装**；本轮新增的是独立构建的最小变体，不含这些调用或模块。

## 本机事实核对

| 编号 | 校验项 | 结果 | 证据/说明 |
| --- | --- | --- | --- |
| D01 | 设备连接和型号/代号 | 通过（本机实测） | `device`；`MiTV-MFFU1/beekeeper`；见 [设备基线](device-baseline.md) |
| D02 | 硬件平台、Android、构建、内核、页大小 | 通过（本机实测） | `mt9655/mt5877`、Android 14、`OS3.0.109.0.UFFMAMN`、指定 5.15.148 字符串、页 4096 |
| D03 | 当前槽、Bootloader、Verified Boot、SELinux | 通过（本机实测） | `_a`、locked、green、Enforcing；未发生人为改动 |
| D04 | 普通 ADB 身份 | 通过（基线，不是 Root） | UID 2000、GID 2000、有效能力零；不能据此认定取得了 Root |
| D05 | 无可用 `su`/普通 shell 受限 | 通过（可见范围） | 常见 su 路径不存在；`/data/adb` 拒绝，不能推断其内部无文件 |
| D06 | 分区与受保护边界 | 已记录 | `boot_a=mmcblk0p26` 等映射与用户清单一致；无独立 recovery/init_boot/vendor_boot |
| D07 | 能否从普通 shell 读取 boot 备份 | 否（Permission denied） | 一字节丢弃读取被拒；本阶段无需、也不能用普通 ADB 做原厂 boot 备份 |
| D08 | `IpSecService` 与选定内核配置 | 已记录（仅静态条件） | `IIpSecService` 存在；XFRM/ESP 配置开启，`CONFIG_USER_NS` 未开，CFI 严格；**不等于可被攻破** |
| D09 | `bt-wakeuprc` 风险线 | 已确认存在 | 本机 init rc 定义 oneshot 用 vendor root 服务，脚本对 shell 不可读；第一实验不直接用它 |
| D10 | 运行时 Root 是否已在 27U 109 复现 | **已复现（本机实测，attempt 2）** | 当前开机内设备回环 shell 实际返回 `uid=0`、`context=u:r:shell:s0`；详见 D16/S15。不是持久化或重启后验证。 |
| D11 | 普通重启后/五次冷拔电/显示等验收 | 未测试、不适用本阶段 | 当前只以当前开机 UID 0 为里程碑，不把持久或硬件验收写成通过 |
| D12 | `init` 是否导入并调用 libbase 日志析构函数 | 本机文件静态证据；attempt 1 未触发 | 从本机只读取得的 init 导入 `libbase.so::LogMessageD1Ev`；“Untracked pid %d” 日志路径反汇编中有该析构函数调用。attempt 1 实际安装/启动后 hook 超时，没有触发。证据：init 导入与日志路径 |
| D13 | 官方 DFRoot 内嵌模块与本机内核的模块版本兼容性 | 静态推断，未加载 | 官方 `android14-5.15` 模块 `vermagic=5.15.202-dirty`；本机为 `5.15.148-android14-11-g37010446f523`；本机 `CONFIG_MODULE_FORCE_LOAD` 未设置、`CONFIG_MODVERSIONS=y`，预计 `insmod` 失败。证据：预检原始输出 |
| D14 | init→shell 的 SELinux 转换与网络权限 | 策略静态推断，未执行 | 本机策略有 `init -> shell` 的 `process transition`，`shell` 属于 `netdomain` 且对 `shell_exec` 有 entrypoint；init 当前 `Seccomp: 0`、有效能力全开。这是执行设计依据，不是 root 成功证据。 |
| D15 | init 的 `ShouldLog` 调用与 attempt 2 目标 | 本机文件静态证据；attempt 2 实际触发 | 本机 init 导入 `libbase.so::ShouldLog` 和 `StringPrintf`；“Untracked pid %d” 路径在构造 `LogMessage`/调用 `LogMessageD1Ev` 之前调用 `ShouldLog@plt`。attempt 2 目标文件偏移 `0x249d0`，首条指令 `0xa9be7bfd`，payload 分支编码 `0x1400a00b`。证据：init ShouldLog 路径 |
| D16 | 当前开机运行时 UID 0 证据 | **通过（本机实测）** | 设备回环 shell 实际返回 `uid=0(root) gid=0(root) groups=0(root),3009(readproc) context=u:r:shell:s0`；`getenforce=Enforcing`；`CapPrm/CapEff/CapBnd=000001ffffffffff`；`NoNewPrivs: 0`；`Seccomp: 0`；与基线同一 `boot_id`。监听为 `0100007F:0913`（设备回环），列表进程 PID 14307、PPID 1；本次 shell PID 14502。原始证据：root-shell-raw.txt |
| D17 | root 通道存在时普通 ADB 对照 | 通过（本机实测） | root 验证后普通 ADB 仍为 UID 2000、Enforcing；`/system/lib64/libbase.so` 读回哈希与基线一致；`boot_id` 未变；设备仅回环监听 2323。证据：attempt2-post-root-baseline-raw.txt |
| D18 | ADB TCP 远程调试配置与开机自启条件（只读） | 已检查；**未做重启后验证** | 23:09 只读检查：`persist.adb.tcp.port=5555`、`service.adb.tcp.port=5555`、`adb_enabled=1`、`init.svc.adbd=running`、`sys.usb.config=adb`、`sys.usb.configfs=1`、`ro.adb.secure=0`、`ro.build.type=user`。/system/apex 的 adbd 服务带 `disabled`；init.usb.rc 中 adbd 由 `sys.usb.config=adb` 等触发启动，`persist.adb.tcp.port` 本身不启动 adbd。当前 root shell 为 `u:r:shell:s0`/Enforcing，列举 `/data/property`、`/data/misc/adb` 被拒；未尝试修改配置。证据：ADB 配置只读记录、adbd 初始化定义 |
| D19 | 从当前 shell 域临时关闭 SELinux enforcing | **失败（本机实测，状态未变）** | 23:26 通过现有 root shell 写 `/sys/fs/selinux/enforce`，`WRITE_RC=1`；随后 `/sys/fs/selinux/enforce` 仍为 `1`、`getenforce=Enforcing`。logcat 明确记录 `avc: denied { setenforce }`（`scontext=u:r:shell:s0`、`tcontext=u:object_r:kernel:s0`、`tclass=security`），说明仅有 `selinuxfs` 文件写权限不够，当前 shell 域没有 `setenforce` 安全类权限。未发生 Permissive、未安装新 APK、未重启。证据：enforce 写入测试、AVC 记录 |
| D20 | init 域 shell 候选的静态可行性 | **未执行；静态判定当前策略下不可行** | 离线构建 v3（APK SHA-256 `ae3c21670291a0f7f8f642ef9c4b4c94a7aeabfa423e19cce9f05472fe028df4`，payload 864 B），未安装。policy 只有 `neverallow init file_type (file (execute_no_trans))` 及 fs_type 对应规则，没有 `allow init shell_exec ... execute_no_trans`、没有 `typetransition init shell_exec process shell`；`setenforce` 只有 neverallow/dontaudit，没有 allow。因此无法由当前 hook 派生 init 域交互 shell。证据：策略复核、[候选说明](../work/runtime-root/experiment-109-init/README.md) |
| D21 | 通过 DFRoot LKM 把当前 boot 的 SELinux 降为 Permissive | **成功（本机实测）** | 2026-12-18 00:33 安装并启动 v7 后，应用通过 crash_dump bridge 把 LKM 写入 `/vendor/lib/modules/mtk_test_cdev.ko` 页缓存，init hook 以 `vendor_modprobe` 执行 insmod；`/dev/df3` 出现、native exit=0。随后 shell 域 root shell 与普通 ADB 的 `getenforce` 均为 `Permissive`，`/sys/fs/selinux/enforce=0`；与基线同一 `boot_id`、未重启。证据：v7 应用日志、最终状态 |
| D22 | 在 Permissive 下取得 init 域 UID 0 shell | **成功（本机实测）** | 从现有 shell 域 root shell 执行 `runcon u:r:init:s0 /system/bin/sh`，实际输出 `CTX=u:r:init:s0`、`Uid: 0 0 0 0`；原 root shell 仍为 `u:r:shell:s0`，可与 init 域命令对照。设备未重启。证据：init 域验证日志、最终状态 |
| B01 | 阶段 B 再次读取只读基线 | 通过（本机实测） | 2026-12-17T12:16:53Z：`device`、UID 2000、零有效能力、Enforcing、locked、green、`_a`，仍为 `OS3.0.109.0.UFFMAMN`；boot identity 与上轮相同、uptime 连续增加约 1169 秒；此前安装的 `df.root`、`me.weishu.kernelsu`、Magisk 包名均无匹配。原始日志（已脱敏）：baseline-raw.txt |
| B02 | 阶段 B2 只读复检与静态预检 | 通过（本机实测 + 离线） | 2026-12-17T12:40:37Z：仍为 `OS3.0.109.0.UFFMAMN`、UID 2000、Enforcing、locked/green、`_a`；`boot_id` 与上一轮相同；无 `df.rootmin` 包、无 `/dev/df`、2323 端口未监听。libbase/init 的 SHA-256 与本轮构建基线一致。原始日志：baseline-raw.txt、preflight-static-raw.txt |

## 公开材料与候选校验

| 编号 | 校验项 | 结果 | 说明 |
| --- | --- | --- | --- |
| S01 | 32U 公开仓库可复现实验构建 | 未提供 | 只有文档、探测与恢复脚本；维护者明确未发布 APK。已记录 commit `67130be…` |
| S02 | 27U 120 上游 DFRoot 4.7 | 失败（公开自述） | 页缓存写入步骤有报出，但 hook 超时、维护者称不能直接套 32U 构建；不是本机结果 |
| S03 | DFRoot 参考源码与正式 tag 的版本区别 | 已核准 | `research/DFRoot` master `7a6513a…` 有后续 `libbase.so` 回退；官方 v4.7 tag/源码副本是 `49e992e…`，只走 `libc++.so` hook。两者不能混称 |
| S04 | 上游 DFRoot 本地构建条件 | 未完成 | 已有 Java/SDK/NDK，但本机没有 Android CMake 和 Podman/DDK；WSL 访问被拒。官方 APK 的 KO 已内置；从源码重编译尚需解决原生依赖，不能宣称可立即构建 |
| S05 | DFRoot v4.7 官方 APK 的来源与完整性 | 下载通过（未安装） | 84,071 B，SHA-256 `9e193ffdaada8577e14a04fb19403256b3fa4991fae1331c7956e083c098a7b1`，与 GitHub API digest 一致；APK v2 签名 PASS，证书主题 CN=KSU Manager；包 `df.root` 407，声明 INTERNET、RECEIVE_BOOT_COMPLETED、WAKE_LOCK、QUERY_ALL_PACKAGES。来源：[材料清单](../work/runtime-root/provenance/artifacts.json) |
| S06 | KernelSU v3.3.1 官方 APK（仅作原流程 `libksud.so` 来源） | 下载通过（未安装） | `tiann/KernelSU` 官方 release；13,637,206 B，SHA-256 `b4a059ace71de2fa65cc7f12b1c58d55fc23ab25e057ee4230ce779742abe450`，与 API digest 一致；APK v2 签名 PASS；包 `me.weishu.kernelsu` 32680，含 `lib/arm64-v8a/libksud.so`；有 INTERNET、ACCESS_NETWORK_STATE、RECEIVE_BOOT_COMPLETED 等权限。它本身不是 Root 实现，未启动 |
| S07 | 官方 v4.7 是否满足当前最小运行时边界 | **不满足，阻断安装** | `bootstrap.c` 的 `set_partitions_ro()` 对 `_a/_b` 和 `super/misc/steady` 块设备执行 `BLKROSET`；集合包含保护分区。还有 `libksud.so late-load` 可能写 `/data/adb`。需构建去掉块设备操作的变体或明确获用户接受，不能默认运行 |
| S08 | 公开第三方修补 `boot.img` | 隔离且哈希相符 | 属持久 Magisk 路线，本阶段不用；不得刷入或取消隔离 |
| S09 | 公开内核模块/实验版 APK 在本机上的执行结果 | 历史状态；自建变体已执行，见 S19/S20 | 公开原包当时未执行；后续自建 DFRoot LKM 变体 v4/v6 失败、v7 成功加载适配 LKM 并取得 Permissive 与 init 域。公开原包仍未安装。 |
| S10 | 109 专用最小变体 attempt 1 构建 | 构建通过；后被安装并执行 | 当时产物 `DFRootMin-109-test.apk`，24,852 字节，SHA-256 `b05a5545eb6699bb8e9cc20c2529819fd1025a83699aee797852b9b0f23c839d`；只声明 INTERNET，只有一个 Activity；不加载模块、不安装 SU manager。已归档到 `attempts/attempt-1/`。 |
| S11 | 109 最小变体的运行时结果（截至 attempt 1 前） | 历史状态：未执行 | 在 attempt 1 前未安装/未启动/未触发；**没有 UID 0 结果**。实际执行结果见 S13。 |
| S12 | 109 变体首次安装尝试 | **失败，未安装** | 2026-12-17 20:55（Asia/Shanghai）用 SHA-256 `0908737758bb9049a46e6066378d7d205f2bab6ba0c6e67d0c01485bcd465cba` 的 APK 尝试安装；包管理器拒绝：targetSdk 30+ 要求 `resources.arsc` 未压缩且 4 字节对齐。`pm path df.rootmin` 失败，没有安装成功。之后仅在构建脚本中把 `AndroidManifest.xml`/`resources.arsc` 改为 Stored（并保留 zipalign）后重签；修复后的 attempt 1 产物见 S10。失败原始记录：install-raw.txt |
| S13 | 109 变体 attempt 1 实际运行 | **失败：hook 超时，未取得 Root** | 2026-12-17 20:56 安装成功、20:57 启动一次。应用写入 libbase trampoline/shellcode 并读回验证，10 秒后超时；随后 `cleanup verified`、native exit=2。普通 ADB 仍为 UID 2000/Enforcing，libbase 读回哈希与基线一致，`/dev/df` 不存在，2323 无设备监听。原始记录：post-launch-raw.txt；归档说明：[attempt 1 STATUS](../work/runtime-root/experiment-109/attempts/attempt-1/STATUS.md) |
| S14 | 109 变体 attempt 2（`ShouldLog` 目标）构建 | 构建通过；后被更新安装并执行成功 | 产物 `work/runtime-root/experiment-109/build/DFRootMin-109-test-v2.apk`，24,852 字节，SHA-256 `c5504deae5a225e4490c7ba98026217c14b778c3349cd0a8d7b0fd7edc184407`，包 `df.rootmin` versionCode 2、versionName `0.2-test`；只声明 INTERNET，只有一个 Activity。实际结果见 S15。 |
| S15 | 109 变体 attempt 2 实际运行 | **成功：当前开机内 UID 0** | 2026-12-17 21:14 更新安装 versionCode 2，21:52 启动一次；21:52:38 检测到 `/dev/df`，21:52:40 `cleanup verified`、native exit=0。设备回环 shell 实际返回 `uid=0`、`context=u:r:shell:s0`、Enforcing、全能力、同一 `boot_id`；普通 ADB 仍为 UID 2000/Enforcing。原始记录：attempt2-post-launch-raw.txt、root-shell-raw.txt。归档：[attempt 2 STATUS](../work/runtime-root/experiment-109/attempts/attempt-2/STATUS.md) |
| S16 | 109 上的公开 Magisk root 指南 | **公开自述，未在本机复现** | [MiTV-Beekeeper-Tools issue #5](https://github.com/Packeting1/MiTV-Beekeeper-Tools/issues/5) 给出 `adb reboot bootloader` → `fastboot flashing unlock`（会清数据）→ 刷第三方修补 `boot.img` → 安装 Magisk v31.0 的步骤，另一名 109 用户回复成功。隔离的修补镜像离线显示它使用 Magisk ramdisk；`.backup` 只有 `.magisk`、`.rmlist` 和原始 `init` 链接，没有完整原厂 boot 备份。本机未解锁、未刷写、未安装 Magisk。证据：[离线检查](../work/runtime-root/experiment-109-boot-inspect/README.md) |
| S17 | DFRoot 5.15 LKM 的 vermagic 适配 | **历史；已由 S20 完成加载** | 从官方 DFRoot v4.7 提取的 `android14-5.15` 模块原始 SHA-256 `8ab025fc0ed6ecff6d1acce0e0c66ea1184fb70ee83ee2d62251d5ea2ea93a1c`（vermagic `5.15.202-dirty`），只改 `.modinfo` 为设备实际 vermagic 后产出 `5c875994e8586a9729c26551e9ef5cb4f09c3ea5676e3786c75c08471cbc1dfc`。模块无签名、`__versions` 为空，导入 `register_kprobe` 等符号。后续由 S20 的 v7 通过 crash_dump bridge 从临时 vendor_file 加载并实测成功；曾担心的 GKI `MODULE_SIG_PROTECT`/CFI/符号保护没有阻断，以实测为准。详情：[离线候选](../work/runtime-root/experiment-109-lkm/README.md) |
| S18 | DFRoot LKM 加载变体 v4 | **历史；v4 已安装并失败（S19），v7 最终成功** | APK `DFRootMin-109-lkm-v4.apk`，28,948 字节，SHA-256 `e3c5a40b93f762e4341127c27086a3d820ff9cff3d4686603ead8751414c58ed`；包 `df.rootmin` versionCode 4，marker `/dev/df3`。native 先替换 `/vendor/lib/modules/mtk_test_cdev.ko`（15,104 B）页缓存，init hook 以 `vendor_modprobe` exec `/vendor/bin/insmod`；payload 440 B、嵌入 LKM 13,384 B。v4 因 App 域读 vendor 文件被拒而未加载；v7 最终加载成功。详情：[离线候选](../work/runtime-root/experiment-109-lkm/README.md) |
| S19 | LKM loader v4/v6 的失败尝试 | **失败（本机实测，状态已恢复）** | 00:24 安装并启动 v4：libbase hook/清理成功，但 App 域直接打开 `/vendor/lib/modules/mtk_test_cdev.ko` 返回 `EACCES`，没有触发 hook、没有加载模块，仍 Enforcing。00:30 运行 v6（加入 crash_dump bridge）：crash_dump64 辅助代码写入成功，但读取原 vendor 页时 `g_helper_target` 未初始化，helper 以 `argc < 3` 退出，新 bridge 读取失败；随后 libbase 和 crash_dump64 均恢复并校验，仍 Enforcing。对应 APK SHA-256：v4 `e3c5a40b93f762e4341127c27086a3d820ff9cff3d4686603ead8751414c58ed`，v6 `950c172491a23e9daa47a88956e40b355633b5011373751cd66b623ea792ea64`。证据：v4 日志、v6 应用日志 |
| S20 | LKM loader v7 经 crash_dump bridge 加载 DFRoot LKM | **成功（本机实测）** | 00:33 安装并启动 v7，APK `DFRootMin-109-lkm-v7.apk`，28,948 字节，SHA-256 `3ba274ade1c3b698c0812e4e98a5c010adf8b17aac73ca74353f81077aa5b0b9`；包 `df.rootmin` versionCode 7、versionName `0.7-lkm`。应用写 libbase hook、crash_dump64 helper，再通过 bridge 写 vendor 模块页 13,392 字节并读回校验；00:33:44 出现 `/dev/df3`，00:33:49 native exit=0，`getenforce=Permissive`、`enforce=0`。vendor 文件自动恢复失败（helper 读回 0 字节），crash_dump64 与 libbase 已恢复；未重启。证据：v7 应用日志、v7 启动监控 |
| S21 | 在 Permissive 下验证 init 域 shell | **成功（本机实测）** | 通过现有 shell 域 root shell 执行 `runcon u:r:init:s0 /system/bin/sh`，返回 `CTX=u:r:init:s0`、`Uid: 0 0 0 0`；未重启、未安装新包、未添加持久化。证据：init 域验证、最终状态 |
| S22 | 开机持久化变体 v8/v9 与 boot receiver（同 boot 测试） | **构建并安装；显式调用测试通过** | v8（versionCode 8，SHA-256 `daf9e2895c8fcbe98b8f0f5f1a9227a2db88a5608786ca36a42db3313bc5fcbf`）增加 `BOOT_COMPLETED` receiver；v9（versionCode 9，SHA-256 `006af9a96fbf5a35396e79171b70af8ab7d7345df80740e1c9c735c02771b7ec`）在 init hook payload 中增加 shell worker，等待 Permissive 后执行 `/data/user_de/0/df.rootmin/boot`。bootstrap 二进制已放入应用 device-protected 目录（SHA-256 `354ac4ce96d047dff06e69fb8ea143558147e8c81402f663930cb6bc58b58471`）。在当前 boot 设回 Enforcing 后显式调用 BootReceiver：恢复 Permissive、重新出现 `/dev/df3` 和 `/dev/df_boot`；LKM 的 UMH 路径未执行（`/dev/dfm0` 不存在），因此 boot 依赖被改为 payload shell worker。证据：v9 Enforcing 测试、boot receiver 测试 |
| S23 | 重启后开机自动恢复验证 | **失败/受阻：ADB 丢失，当前无法操作设备** | 01:01 左右执行普通重启；重启后 ADB 短暂可连（`sys.boot_completed` 从空变为 1），首次只读检查为 UID 2000、Enforcing，`/dev/df3`、`/dev/df_boot`、`/dev/dfm0` 均不存在。随后 ADB 变为 offline，TCP 5555 与 2323 均关闭；设备仍能 ping 通，Wake-on-LAN 未恢复 ADB。未能观察 BootReceiver 是否执行；当前 boot 的 SELinux/root 状态未知，开机自动恢复 root/ADB 未验证成功。证据：重启前记录、重启后监视、延迟检查（ADB offline） |
| S24 | 开机持久化后续离线准备 v10 | **仅离线构建；未安装、未验证** | v10 APK SHA-256 `6d51c12d2c2a99abf46c2e6508c9c39bf891482d85bbb2d2a25194322266fbe2`，33,044 字节，versionCode 10；bootstrap SHA-256 `24433b9220d6825a780e14cab8fd15aecbd86292ce050197589592482ec58479`。bootstrap 增加基于 `/proc/net/tcp` 的 5555 端口看护循环（缺失时设置 ADB 属性并 `ctl.restart adbd`）和 root shell 重启循环；APK 增加额外启动 action、持久化周期 JobScheduler（ID 1091）、NotificationListenerService，并缩短 marker 后等待。NotificationListener 仍需恢复后授予通知访问。设备自 01:11 起 ping 不可达，当前无法安装或验证。详见 [LKM 目录说明](../work/runtime-root/experiment-109-lkm/README.md) |
| S25 | 11:58 用户 ADB 恢复、v11 与 v12 手动验证 | **成功（当前 boot 内）** | 11:58 用户打开 ADB 后，11:50 boot 的 marker `/dev/df3` 已存在但无 `/dev/df_boot`；安装 v11 后 `MY_PACKAGE_REPLACED` receiver 与 Activity 双触发，恢复 Permissive 和 root shell。v11 改为先 patch crash_dump/vendor 再安装 libbase hook；v12 增加等待 `/dev/df_boot` 后才 cleanup。v12 包替换触发实测成功，root shell UID 0、Permissive；v12 APK SHA-256 `833651554baabd7123279d8c821b9d080f2f397b67a4cabd2ac704ef6df7ff70`。证据：v11 恢复日志、v12 手动验证 |
| S26 | 12:44 v12 重启后开机自动恢复验证 | **未完成；设备重新不可达** | 12:44:55 重启后，12:45:17 短暂出现 ADB device，随后丢失；未观察到 `boot_completed=1`，12:47 起设备 ping 不可达。无法判断是设备关机、待机还是启动异常；v12 开机自动恢复仍未验证成功。主机观测脚本等待设备重新上线。证据：v12 重启前状态、观测日志 |
| S27 | v12 开机自动恢复（挂起后恢复） | **成功（同一 boot 挂起恢复后）** | 12:44 boot 由 NotificationListenerService 自动触发两次：第一次在 12:45:19 因 `splice pipe->udp: 24 expected 40` 失败；第二次从 12:46:04 运行到 vendor patch 中段后系统挂起。16:25 恢复后同一进程继续，16:25:05 完成 vendor patch、16:25:09 `/dev/df4`、16:25:11 `/dev/df_boot`、16:25:12 Permissive/root。主机 grace monitor 在 `boot_completed=1` 时先发现 root shell，之后才运行 watchdog/finalize，未先启动 Activity。16:25:49 复核 ADB 可用、Permissive、root shell UID 0、init 域 UID 0、包 v12、listener/job/marker 齐全。证据：monitor 日志、boot auto 复核 |

旧候选 APK 记录在 [work/runtime-root/downloads/](../work/runtime-root/downloads/) 与
[官方 release 元数据](../work/runtime-root/provenance/artifacts.json) 中；本轮自建
LKM 变体已按用户确认安装并执行，v4/v6 失败、v7 成功，见 S19/S20。这里的清单
不是“已测试安全”的声明。

## 阶段 B2：109 专用最小变体（attempt 2 成功取得 UID 0）

本机静态证据与产物记录在
[工作目录](../work/runtime-root/experiment-109/README.md) 和
[变体说明](runtime-root-minimal-109.md)。要点：

- **attempt 2 实际结果（成功）**：2026-12-17 21:14 更新安装 versionCode 2 的 APK，
  21:52 启动一次；21:52:38 检测到 `/dev/df`，21:52:40 `cleanup verified`、native
  exit=0。通过主机 ADB forward 访问设备回环 root shell，实际返回
  `uid=0(root) gid=0(root) context=u:r:shell:s0`、`Enforcing`、全能力、`Seccomp: 0`，
  与基线同一 `boot_id`。监听进程 PID 14307（PPID 1），本次 shell PID 14502；
  普通 ADB 仍为 UID 2000/Enforcing，libbase 哈希恢复。原始记录：
  root-shell-raw.txt、
  attempt2-post-root-baseline-raw.txt。
- **attempt 1 实际结果**：目标
  `_ZN7android4base10LogMessageD1Ev`（libbase 文件偏移 `0x24c90`，首条指令
  `0xd10183ff`）。2026-12-17 20:56 安装 versionCode 1 的 APK，20:57 启动一次；
  应用成功写入 492 字节 payload 和 16 字节 trampoline 并读回验证，但等待 10 秒后
  hook 超时，没有 `/dev/df`、没有 root shell；应用随后 `cleanup verified`、
  native exit=2。普通 ADB 仍为 UID 2000/Enforcing，libbase 读回哈希
  `e2ae544f…f284` 与基线一致。原始日志：
  post-launch-raw.txt。
  失败原因尚未最终确认；当前假设是 init 的 INFO 日志路径被过滤或该日志语句没有
  构造 `LogMessage`，因此没有调用目标析构函数。
- **attempt 2 目标**：当前设备 `/system/lib64/libbase.so`
  SHA-256 `e2ae544fd269592393a3f5568dda29a300ab6e20a55d57ad9b8f60b1f096f284`；
  `_ZN7android4base9ShouldLogENS0_11LogSeverityEPKc` 位于文件偏移 `0x249d0`，首条
  指令 `0xa9be7bfd`；尾部代码洞 `0x4c950` 有 1712 字节零空间。本机 init 导入
  `ShouldLog`，其 “Untracked pid %d” 路径在构造 `LogMessage`/调用
  `LogMessageD1Ev` 之前调用 `ShouldLog@plt`（init 反汇编 0x171930），因此不依赖
  日志级别或 `LogMessage` 是否真正构造。证据：
  init-shouldlog-xrefs.txt。
- **payload**：492 字节，补齐 496 字节；入口偏移 `0xac`，写入地址 `0x4c9fc`；
  attempt 2 的 hook 分支编码 `0x1400a00b`。离线分析记录：
  payload-offline-check.txt。
- **原语目标**：只写 `/system/lib64/libbase.so` 页缓存；不调用 `BLKROSET`，不加载
  内核模块，不安装 KernelSU/SU manager，不写 `/data/adb`，不启用 BootReceiver。
- **root shell 设计**：hook 在 init 主线程执行，检查 uid/tid 后设置
  `/proc/self/attr/exec=u:r:shell:s0`，执行 `/system/bin/sh` 启动只绑定
  `127.0.0.1:2323` 的 toybox nc；attempt 2 实际得到 **UID/GID 0、SELinux
  `u:r:shell:s0`**，不是 init 域、不是 Permissive，并且 `getenforce` 仍为 Enforcing。
- **attempt 2 应用产物**：`work/runtime-root/experiment-109/build/DFRootMin-109-test-v2.apk`，
  24,852 字节，SHA-256
  `c5504deae5a225e4490c7ba98026217c14b778c3349cd0a8d7b0fd7edc184407`；包
  `df.rootmin` versionCode 2、versionName `0.2-test`，v2 签名通过，证书 SHA-256
  `7a48827d155290972204cffe1b6b7d60415f1e2aae20e6fd5bb5d2648f3b04e8`；仅
  `INTERNET` 权限、单个 MAIN/LAUNCHER Activity、无 receiver/service、无开机广播。
- **LKM 阻断**：官方 APK 内嵌 `android14-5.15` 模块的 `vermagic` 为
  `5.15.202-dirty`，本机为 `5.15.148-android14-11-g37010446f523`，且
  `CONFIG_MODULE_FORCE_LOAD` 未设置。预计不能加载；未实际尝试。
- attempt 1 产物、源码、安装与运行日志归档在
  [attempt-1](../work/runtime-root/experiment-109/attempts/attempt-1/STATUS.md)。
- attempt 2 已按确认更新安装并成功执行，产物/源码/日志归档在
  [attempt-2](../work/runtime-root/experiment-109/attempts/attempt-2/STATUS.md)。
  attempt 2 结束时残留（历史）：`df.rootmin` versionCode 2、设备回环 root shell
  监听者、主机 ADB forward 和 `/dev/df`；后续已更新为 LKM 变体，见 S19/S20。

## 阶段 C：经 DirtyFrag 加载 DFRoot LKM（Permissive + init 域）

用户将目标更新为在 Bootloader 无法解锁的前提下继续尝试漏洞路径，并批准了一次性
LKM 加载测试；之后明确可直接继续操作。

- **v4（versionCode 4）失败**：应用已成功改 libbase 页缓存，但作为 App 域进程直接
  打开 `/vendor/lib/modules/mtk_test_cdev.ko` 被 SELinux 拒绝（`EACCES`）。应用随后
  恢复 libbase，未触发 hook、未加载模块、SELinux 仍 Enforcing。
- **v6（versionCode 6）失败**：加入官方 DFRoot 的 crash_dump bridge（1472 字节
  helper），先改 `crash_dump64` 页缓存再通过其读取 vendor 文件页。第一次读取时
  `g_helper_target` 尚未初始化，helper 以 `argc < 3` 退出；应用恢复 libbase 与
  crash_dump64，仍未加载模块。v5 已构建但未启动。
- **v7（versionCode 7）成功**：修复 helper target 初始化后，bridge 成功把 13,392 字节
  的 LKM 前缀写入 vendor 模块页缓存并读回校验；`ShouldLog` hook 创建 `/dev/df3`，
  init 子进程以 `u:r:vendor_modprobe:s0` 执行 `insmod`。00:33:44 出现 marker，
  00:33:49 native exit=0；`getenforce=Permissive`、`/sys/fs/selinux/enforce=0`。
  再从现有 shell 域 root shell 执行 `runcon u:r:init:s0 /system/bin/sh`，得到
  `CTX=u:r:init:s0`、`Uid: 0 0 0 0`。整个过程与基线同一 `boot_id`，未重启。
- **产物**：v7 APK SHA-256
  `3ba274ade1c3b698c0812e4e98a5c010adf8b17aac73ca74353f81077aa5b0b9`，28,948 字节，
  包 `df.rootmin` versionCode 7、versionName `0.7-lkm`。详情见
  [LKM 目录说明](../work/runtime-root/experiment-109-lkm/README.md)。
- **残留**：vendor 模块页缓存自动恢复失败（Permissive 下 helper 读回 0 字节），
  `/vendor/lib/modules/mtk_test_cdev.ko` 前 13,392 字节仍为 LKM；crash_dump64 与
  libbase 已恢复并读回校验。`/dev/df3`、`/dev/df`、versionCode 7 应用、2323 回环
  root shell 和主机 forward 仍在。未持久化，未重启。

## 本地交接资料校验

执行命令（本机 Python 3，仅本机文件，不调用 ADB；早期 Windows 主机也可用其
`tools\validate_docs.py`）：

```sh
python3 tools/validate_docs.py
```

最近一次结果（退出码 0）：

```text
VALIDATION PASS
required files checked: 12
markdown files scanned: 10
local links checked: 249
external links observed (not fetched): 12
redacted evidence/log files scanned: 151
evidence hashes checked: 41
quarantined third-party image matches its recorded SHA-256
downloaded artifact hashes checked: 2
handoff privacy scan: PASS
```

校验覆盖：

- 必交文件存在：`AGENTS.md`、本状态面板、设备基线、技术研究、来源审查、风险与回退、
  执行手册、校验脚本、隔离说明和阶段 B 产物来源清单。
- Markdown 文档中的本地相对链接存在，路径不逃出工作区；外链只计数、不联网检查。
- `evidence/sha256-manifest.txt` 中 41 个脱敏后证据文件的 SHA-256 与磁盘一致。
- 隔离的第三方镜像仍为 `UNVERIFIED-DO-NOT-FLASH-…bin`，大小和 SHA-256 与来源记录
  一致，未重新出现 `boot.img` 原名。
- `work/runtime-root/provenance/artifacts.json` 中下载的 DFRoot、KernelSU APK 的
  字节数和 SHA-256 与磁盘一致。
- 对 `AGENTS.md`、`docs/` 和历史审计正文做脱敏扫描：无邮箱、UUID 样式标识、
  MAC 样式地址或 `ro.boot` 标识字段值。`work/.../logs` 的原始设备标识不进入 docs。

## 2026-12-18 00:40 停止点与清理确认（重启前，历史）

本阶段目标已经达成：当前开机内已取得 **Permissive + init 域 UID 0**（见 S20/S21、
D21/D22，同一 `boot_id`）。按规则已停止操作，没有启用持久化、安装 SU manager、解锁
Bootloader 或刷写分区，也没有执行清理。当前保留：

- 设备回环 2323 root shell 监听者（此前为 `toybox nc -s 127.0.0.1 -p 2323 -L
  /system/bin/sh -l`）；现有 shell 仍为 `u:r:shell:s0`，可在其中执行
  `runcon u:r:init:s0 /system/bin/sh` 得到 init 域 shell。
- 主机 `adb -s 10.1.0.22:5555 forward tcp:2323 tcp:2323`，只绑定主机
  `127.0.0.1:2323`。
- `/dev/df`、`/dev/df3` 互斥文件；已安装的 `df.rootmin` versionCode 7；Activity
  可能仍在运行。
- `/vendor/lib/modules/mtk_test_cdev.ko` 前 13,392 字节页缓存仍为 LKM；应用在成功
  后尝试恢复时失败。
- `/apex/com.android.runtime/bin/crash_dump64` 与 `/system/lib64/libbase.so` 已恢复
  并读回校验。

若需要清理或结束当前通道，必须另行取得用户明确确认，再按[执行手册](runbook.md)阶段 E
处理：仅结束本次创建的监听者/转发、按确认卸载本次专属 APK，或在用户确认后普通
重启以清除 `/dev/df`、`/dev/df3`、vendor 页缓存残留并恢复 Enforcing；重启后只读
核对 UID 2000、Enforcing、locked/green、构建/槽位未变。不要自行重启、卸载、杀
系统服务或清 `/data/adb`、cache、metadata、userdata 或保护分区。官方 v4.7 原包仍
未获准安装。

## 当前停止点（2026-12-18 01:10，重启后）

- 当前无法通过 ADB 访问设备：主机 `adb -s 10.1.0.22:5555` 显示 offline/not found，
  TCP 5555 与 2323 都关闭；设备仍可 ping 通。重启前那个 boot 的 Permissive/init 域
  root 已随重启结束；当前 boot 是否自动恢复权限未知，不能假定成立。
- 停止原因：ADB 丢失，按项目规则立即停止。未再次自动重启、未继续重试、未执行清理。
- 已安装 versionCode 9 的 boot receiver 变体，bootstrap 位于
  `/data/user_de/0/df.rootmin/boot`；LKM 的 UMH 路径没有执行，持久化依赖 payload
  中的 shell worker 启动 bootstrap。重启后未能观察到 BootReceiver 的实际执行结果。
- 恢复访问需要物理重启/电源循环或 USB ADB，然后重新建立
  `adb -s 10.1.0.22:5555` 连接。恢复后应先只读检查 boot marker、SELinux、adbd
  与 boot receiver 是否执行，再决定是否加入 ADB 看护；当前没有可用的设备状态证据
  支持“开机自动恢复已成功”。
