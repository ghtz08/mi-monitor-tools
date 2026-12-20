# 运行时 Root 研究资料索引

更新时间：2026-12-20 01:12（Asia/Shanghai）

## 当前状态（2026-12-20 01:12，自定义 SELinux 域与 Enforcing 已部署）

- bootstrap v15 已在一次重启后验证：开机加载自编译策略，`init`/`dfrootd`/`dfroot_su`
  为受信任 permissive 域，普通应用和系统服务保持原厂 Enforcing；`su` 返回
  `u:r:dfroot_su:s0`，ADB 和 2323 监听状态符合预期。
- 内核提权漏洞本身仍然存在；开机存在一段临时 Permissive 窗口，策略不写分区，断电
  冷启动未复验。详见[校验结果](validation-results.md)。

## 2026-12-19 23:10 状态（历史，受控 `su` 入口已部署）

- bootstrap v14 已部署并完成一次 ADB 发起重启验证：新 boot 自动恢复 ADB、Permissive
  和 root，自动生成非 setuid 客户端 `/data/local/tmp/dfroot/su` 与 init 域的
  `dfrootd` root 服务；2323 无认证监听已移除。普通 `adb shell` 的 PATH 不含该目录，
  需用 `tools/dfroot-shell.sh` 打开会话后输入 `su`，或使用完整路径。
- 授权为 UID 0/2000 加 root 拥有的白名单；设备上非 shell UID 拒绝尚未实测。断电
  冷启动未复验，不能写成已通过。详见[校验结果](validation-results.md)。

## 2026-12-19 21:30 状态（历史，目标已更新为持久化 Root）

- 用户已确认当前目标为**持久化 Root**：每次开机后由设备自身恢复 SELinux Permissive
  与 `u:r:init:s0` 的 UID 0 root，并自动启用 ADB 远程（TCP 5555），无需人工打开 ADB
  或手动启动应用；`AGENTS.md` 及本组状态文档已同步更新范围说明。
- 最近一次设备实测仍为 2026-12-19 18:58（见下）：v13 在一次 ADB 发起的重启后完成
  自动恢复并自动启用 ADB。断电冷启动尚未验证；21:30 本轮未连接设备，未改变设备状态。
- 本地 `python3 tools/validate_docs.py` 于 21:30 复核通过（10 个 Markdown、本地链接
  与证据哈希全部通过、脱敏扫描 PASS）。

## 2026-12-19 18:58 状态（历史）

- 已在用户确认后安装 APK v13：`RecoveryListener` 自动重试逻辑、NLS 注册
  JobScheduler 任务 1091、`MainActivity` 并发锁均生效。18:53 重启后，**ADB 在
  18:54 无人工开启自动可用**；Root 在第 1、2 次自动尝试失败后，第 3 次于
  18:55 成功，SELinux 变为 Permissive。
- 18:58 最终复核：Root Shell UID 0，init 域 UID 0，v13 bootstrap 在 init 域
  写入六项 ADB 属性均返回 0 并检测到 TCP 5555 监听；APK v13、NotificationListener
  和 JobScheduler 1091（waiting）均正常。本次为一次 ADB 重启验证，断电冷启动
  尚未重复验证。详见[校验结果](validation-results.md)与
  完整重启/重试日志。

## 2026-12-19 18:38 状态（历史）

- 18:16 手动打开 ADB 后恢复访问。18:17 确认又完成一次内核重启，但本次
  SELinux 为 **Enforcing**，`/dev/df4`、`/dev/df_boot`、`/dev/df_adb` 等标记
  均不存在，也没有 `127.0.0.1:2323` 根监听；本轮自动 Root 和自动 ADB 都未恢复。
- 18:22 的事件日志确认 `df.rootmin` 在 18:04:31 启动，
  `libdfroot.so` 原生子进程在 18:04:32 运行；但由于没有 `/dev/df4`，v13 helper
  实际没有被执行。具体原生失败日志已被日志缓冲区轮转覆盖；JobScheduler 任务
  1091 在本次启动也不存在。下一步需要一次受控手动重试并捕获原生日志，尚未执行。
  详见[校验结果](validation-results.md)与本次启动事件日志。
- 18:35 用户批准受控手动重试后，完整 logcat 显示 exploit 成功：`/dev/df4`、
  `/dev/df_boot` 和 native exit=0；当前 SELinux Permissive、Root Shell UID 0、
  init 域 UID 0。v13 helper 的状态日志确认以 init 域写 ADB 属性成功并检测到
  5555 监听。问题进一步定位为**首次开机尝试失败后缺少自动重试**；详见
  受控重试日志。
- 已本地构建重试修复版 APK v13，`RecoveryListener` 最多重试 4 次并注册任务 1091，
   尚未安装或重启验证；详见
   APK v13 构建记录。

## 2026-12-19 18:12 状态（历史）

- 用户报告断电重启并手动打开 ADB 后，只读复核确认发生了内核重启。本次 Root 自动
  恢复成功：SELinux Permissive，根 shell UID 0，init 域进一步验证为 UID 0；
  v12、NotificationListener、JobScheduler 和启动标记均正常。
- **“开机自动启用 ADB”尚未完成**：bootstrap 在 shell 域执行的 ADB 属性写入和
  `ctl.restart adbd` 被属性服务反复拒绝，当前 ADB 是用户手动打开后才可用。
  全局 Permissive 不会绕过该属性服务拒绝；根看护循环仍在每 3 秒重试。详见
  [校验结果](validation-results.md)与15:58 原始记录。
- 已离线准备 bootstrap v13（`runcon` 到 init 域后直接写系统属性，并检查 IPv4/IPv6
  监听）；18:03 在用户确认后已替换设备 helper，旧版保留为 `boot.v10`，APK 仍为
  v12。`--probe` 已验证 init 域和属性写入成功；18:04 发起重启，自动恢复结果仍待
  新 boot 身份确认。详见离线构建记录
  与安装探测记录。
- 18:11 用户确认显示器唤醒且未手动打开 ADB；主机仍无法连接 ADB、TCP 5555 关闭。
  距离重启约 7.5 分钟，本次自动启用未成功，已停止观察，等待手动打开 ADB 后诊断。
  详见重启观察原始日志。

## 2026-12-18 16:26 状态（历史）

- v12 开机自动恢复已验证：12:44 boot 的 NotificationListenerService 自动触发提权，
  因设备挂起而在 12:46–16:25 暂停；16:25 恢复后同一进程完成 vendor patch、
  `/dev/df4`、`/dev/df_boot`、Permissive 和 root shell。主机 monitor 在
  `boot_completed=1` 时先看到 root shell，之后才执行 watchdog/finalize，未先启动
  Activity。
- 当前 ADB 可用；SELinux Permissive；root shell 为 UID 0、`u:r:shell:s0`；
  `runcon u:r:init:s0` 得到 init 域 UID 0；包 v12，NotificationListener 与
  JobScheduler 已配置。设备曾进入系统挂起，因此恢复不是即时完成；保持唤醒时应在
  数秒内完成。

## 2026-12-18 12:52 状态（历史）

- 用户 11:58 打开 ADB 调试后恢复访问；v11 的 boot receiver + Activity 恢复
  Permissive/root。v11 改为先 patch crash_dump/vendor 再安装 hook；v12 增加到
  bootstrap marker 才 cleanup 的等待，v12 的包替换触发实测成功。
- 12:44 重启 v12 后 ADB 只短暂出现，未观察到 boot_completed=1；12:47 起设备
  ping 不可达。当前无法访问，v12 开机自动恢复仍未验证成功；主机观测脚本正在等待。
- 需要设备重新上电并保持开机后再继续。
- 截至 13:05 仍不可达；goal 将标记 blocked，等待用户重新上电并保持开机后再
  resume。v12 已安装并手动验证，但重启自动恢复仍未被设备证据确认。

## 2026-12-18 11:54 状态（历史）

- 设备 11:46 重新上电后一度重新获得 Permissive + init 域 root；v10 已安装，v10
  bootstrap、NotificationListener、持久化 JobScheduler 已配置，应用当时
  `stopped=false`。
- 11:49:58 重启后，ADB 只短暂出现约 9 秒就消失，之后设备能 ping 但 5555 关闭；
  开机自动恢复仍未验证成功，当前 boot 的 SELinux/包状态未知。
- 主机监视器已改为在 ADB 一出现时立即动作，不再等待 boot_completed，并会自动启动
  Activity、root shell、ADB 看护和 v10 finalize；正在等待下一次重启。
- goal 已恢复 active；还需要一次设备重启，并让监视器在早期 ADB 窗口内接管。

## 2026-12-18 01:10 状态（历史）

用户要求配置开机自动恢复最高权限并确保开机后 ADB。已构建并安装带
`BOOT_COMPLETED` receiver 的 versionCode 9 变体，并在重启前的同一 boot 中验证了
显式 receiver 调用、payload shell worker 与 bootstrap 路径。实际重启后 ADB 短暂
可用，随后丢失：TCP 5555 与 2323 均关闭，设备仍可 ping 通，但当前无法再操作设备。

- 重启后首次只读检查为 UID 2000、Enforcing，未见 `/dev/df3`、`/dev/df_boot`、
  `/dev/dfm0`；随后 ADB 变为 offline。**开机自动恢复 root/ADB 未验证成功**，当前
  boot 的 SELinux/root 状态未知。
- 01:11 之后设备 ping 也不可达；主机侧已启动 `recover-on-adb.sh` 等待重新上电。
  离线已准备版本 10（ADB 看护、额外启动触发、JobScheduler 兜底、Notification
  Listener），但未安装、未验证。
- 设备连续三个 goal round 不可达，goal 已标记 blocked；需要重新上电或重新接入 USB
  ADB 后再继续。开机自动恢复 root/ADB 仍未验证成功。
- 已停止操作，未自动重试或再次重启；恢复需要物理重启/电源循环或 USB ADB。
- 详见[校验结果](validation-results.md) S22/S23 与
  [LKM 目录说明](../work/runtime-root/experiment-109-lkm/README.md)。

## 2026-12-18 00:33 当前结果（重启前，历史）

用户目标已扩展到在 Bootloader 无法解锁的条件下继续尝试漏洞路径，直至取得当前
开机内最高权限。该目标已通过 DirtyFrag + crash_dump bridge + DFRoot 5.15 LKM 达成：

- SELinux 已全局变为 **Permissive**（`getenforce=Permissive`、`enforce=0`）。
- 从现有 shell 域 root shell 执行 `runcon u:r:init:s0 /system/bin/sh`，实际得到
  `CTX=u:r:init:s0`、`Uid: 0 0 0 0`；与基线同一 `boot_id`，未重启。
- 成功产物为 `df.rootmin` versionCode 7（`0.7-lkm`），APK SHA-256
  `3ba274ade1c3b698c0812e4e98a5c010adf8b17aac73ca74353f81077aa5b0b9`。
- Bootloader 仍 locked，未解锁、未刷写、未安装 SU manager；没有持久化。
- 当前残留：2323 回环 root shell 与 ADB forward、`/dev/df`、`/dev/df3`、versionCode 7
  应用，以及 `/vendor/lib/modules/mtk_test_cdev.ko` 前 13,392 字节页缓存仍为 LKM
  （应用自动恢复失败）；crash_dump64 与 libbase 已恢复校验。清理/重启需用户决定。
- 详细记录见[校验结果](validation-results.md)与
  [LKM 目录说明](../work/runtime-root/experiment-109-lkm/README.md)。

## 历史路线与决策（2026-12-17）

以下为阶段 B/B2 的历史记录，最终结果见上。

用户已选择：**只研究通过漏洞链在当前开机内取得运行时 Root，暂不追求持久化。**
阶段 B 已核对只读基线并下载、校验官方 DFRoot v4.7 与 KernelSU v3.3.1；静态审查发现
官方 v4.7 会对包含保护分区的块设备调用 `BLKROSET`，原包仍未安装。阶段 B2 发现官方
内嵌的 `android14-5.15` 模块 `vermagic` 与本机 5.15.148 不符，因此自建了一个**不
加载内核模块、不安装 SU manager、只写 libbase 页缓存并由 init 派生回环 root shell**
的 109 专用最小变体。attempt 1（`LogMessageD1Ev` 目标）安装并启动一次后 hook 超时；
attempt 2 改为 `ShouldLog` 后已按用户确认更新安装并启动一次，**在当前开机内取得
UID 0**：设备回环 shell 实际返回 `uid=0(root) gid=0(root)`、`context=u:r:shell:s0`、
Enforcing、全能力，并与基线同一 `boot_id`；普通 ADB 仍为 UID 2000/Enforcing，libbase
页缓存已恢复并读回校验。当前停在取得 UID 0 后的清理确认前：设备回环 root shell
监听者、主机 ADB forward、`/dev/df` 和测试 APK 仍保留，清理尚未执行。这不是持久化
Root，也不是 init 域或 Permissive。

23:26 尝试从当前 shell 域临时关闭 SELinux enforcing 失败：`setenforce` 被 SELinux
拒绝（`security:setenforce`），状态仍为 Enforcing；没有取得 Permissive 或更高权限，
没有安装新包、改配置或重启。细节见[校验结果](validation-results.md)。

23:38 进一步构建了 init 域 shell 的离线候选，但静态 policy 复核显示 init 不能以
`execute_no_trans` 直接 exec shell，且没有域获得 `security:setenforce`；该候选
未安装、未触发，当前不能据此获得 init 域交互 shell。见
[校验结果](validation-results.md)与[候选说明](../work/runtime-root/experiment-109-init/README.md)。

公开仓库 [MiTV-Beekeeper-Tools](https://github.com/Packeting1/MiTV-Beekeeper-Tools/issues/5)
给出了 109 上 Fastboot 解锁 + 第三方修补 boot + Magisk 的自述流程；隔离镜像离线检查
确认它是 Magisk 修补镜像，且不包含完整的原厂 boot 备份。本机未解锁、未刷写、未安装
Magisk；见[校验结果](validation-results.md)与[离线检查](../work/runtime-root/experiment-109-boot-inspect/README.md)。

另离线准备了 DFRoot 5.15 LKM 的 vermagic 适配候选（只改 `.modinfo`），计划
以后经 `vendor_modprobe`/`insmod` 测试；目前**未加载**，兼容性与内核风险未验证。
见[LKM 离线候选](../work/runtime-root/experiment-109-lkm/README.md)。

23:54 已进一步构建 versionCode 4 的 LKM 加载变体
`DFRootMin-109-lkm-v4.apk`（未安装、未触发、未加载模块）。用户随后明确
**Bootloader 无法解锁**、继续尝试漏洞路径；后续优先 LKM/当前 boot 漏洞，不再推进
Fastboot/Magisk 解锁路线。当前设备状态仍为 `u:r:shell:s0` UID 0。

之前完成的只读检查发现了一条 Bootloader + Magisk 的潜在持久路线，但用户没有
选择它；本阶段不执行、不验证、不刷写。公开的第三方修补镜像继续隔离。

接手者先读[根目录 AGENTS.md](../AGENTS.md)。每完成一次有效检查或尝试，都更新
[校验结果](validation-results.md)，不要覆盖历史事实。

## 文档

| 文档 | 用途 |
| --- | --- |
| [校验结果](validation-results.md) | 当前状态面板：本机实测、公开自述、未验证和待办 |
| [设备只读基线](device-baseline.md) | 已核实的本机型号、构建、权限、分区和现状风险 |
| [运行时 Root 技术研究](runtime-root-research.md) | 候选路线、已知技术事实、失败记录和适配边界 |
| [公开来源审查](source-review.md) | 上游提交、可用材料、证据质量与不可直接使用的样本 |
| [风险与回退](risk-and-rollback.md) | 当前开机内的风险、检查方法、清理与停止条件 |
| [执行手册](runbook.md) | 阶段、命令规则、确认门和交接日志要求 |
| [109 最小变体](runtime-root-minimal-109.md) | 无 LKM 的构建、attempt 1 失败、attempt 2 成功与清理残留 |
| [原始只读可行性审计](../ROOT_FEASIBILITY_AUDIT.md) | 2026-12-17 早先完成的历史基线，不随后续选择改写 |

## 参考资料

原始只读 ADB 输出和主机日志（原 `evidence/` 与 `work/runtime-root/logs/`）未随
知识库保留；状态结论、产物哈希和复现步骤汇总在 [校验结果](validation-results.md)
与[设备只读基线](device-baseline.md)。保留的参考材料如下：

- [research/DFRoot/](../research/DFRoot/)：DFRoot 固定提交的只读参考副本。
- [research/dirtyfrag/](../research/dirtyfrag/)：DirtyFrag 上游研究与 PoC 参考。
- [research/redmi-gpro32u-root/](../research/redmi-gpro32u-root/)：32U 运行时 Root 的公开
  文档与核验脚本，不含其适配后的可执行构建。
- [research/public-artifacts/](../research/public-artifacts/)：隔离的第三方 `boot.img`
  及其来源元数据。**不是运行时路线材料，不要刷入。**
- [research/magisk-src/](../research/magisk-src/)：只为查阅 boot 镜像格式而取的上游
  源码片段，不是本阶段实施对象。
- [work/runtime-root/README.md](../work/runtime-root/README.md)：阶段 B 下载物、精确
  v4.7 源码 tag、校验清单和“当前不能直接安装官方原包”的静态审查原因。
- [work/runtime-root/experiment-109/README.md](../work/runtime-root/experiment-109/README.md)：
  109 专用最小变体的源码、构建脚本、产物哈希、attempt 1 失败记录和 attempt 2
  待确认说明。
- [work/runtime-root/provenance/artifacts.json](../work/runtime-root/provenance/artifacts.json)：
  候选 APK 的来源、字节数、SHA-256、签名证书摘要、权限与未安装状态。

## 重建说明

本目录作为知识库只保留文档、源码和构建脚本；编译产物、原始日志与证据、设备提取物
和较大的上游原始元数据已移除，可按以下方式复现：

- `work/runtime-root/experiment-109*/build.sh` 从源码构建对应 APK，需要 JDK、Android
  SDK 平台、Build Tools 36.0.0 与 NDK 30.0.16248370；测试签名由脚本现场生成。
- `work/runtime-root/experiment-109-lkm/boot/build-bootstrap.sh` 构建 v15 的
  `su`、`dfrootd` 与 `bootstrap`，`build-bootstrap-v14.sh` 构建 v14；两者都需要同版本
  NDK、`xxd`。v15 还需先准备 `boot/dfroot-policy-v15.bin`。
- 自定义策略源文件在 `work/runtime-root/experiment-selinux/dfroot-policy.cil`；
  设备端 `secilc` 编译步骤和产物哈希见
  [experiment-selinux/README.md](../work/runtime-root/experiment-selinux/README.md)。
- 官方 DFRoot/KernelSU APK 按 `work/runtime-root/README.md` 记录的哈希与来源重新
  获取；隔离的第三方 `boot.img` 镜像不进入仓库，详见
  [public-artifacts/README.md](../research/public-artifacts/README.md)。

## 状态词汇

- **本机实测**：本次在 `adb -s 10.1.0.22:5555` 上直接取得的结果，并有本地原始记录。
- **公开自述**：作者或用户报告，未在本机独立复现，不能当作本机成功证据。
- **静态推断**：从源码、配置、镜像或哈希推导，尚未由目标机运行结果确认。
- **未验证/待确认**：不能据此采取状态改变动作。
