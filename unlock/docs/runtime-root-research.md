# 运行时 Root 技术研究与阶段边界

本页面向后续实现者，主要讨论**当前开机内的 UID 0 证明**。它是离线资料，不是已经
执行过的步骤，也不保证漏洞在本机可用。执行前必须按 [runbook](runbook.md) 重新
读取目标并取得各状态变化的单独确认。

> 2026-12-19 更新：当前目标已扩展为**持久化 Root**（开机后自动恢复 SELinux
> Permissive、`u:r:init:s0` UID 0，并自动启用 ADB 远程 TCP 5555）。本页阶段 A/B
> 的离线分析保留原样；实际实施与验证记录见
> [validation-results.md](validation-results.md)。

## 1. 已知条件与缺口

| 事实 | 来源 | 对路线的意义 |
| --- | --- | --- |
| 本机为 27U 109，`MiTV-MFFU1/beekeeper`，内核 `5.15.148-android14-11-g37010446f523` | [本机实测](device-baseline.md) | 与 32U 120 的完整内核串一致，但系统版本和产品外形不同，偏移/样本不能混用 |
| 普通 ADB 为 shell、UID 2000、零有效能力、SELinux Enforcing | [本机实测](device-baseline.md) | 取得 UID 0 必须来自真实的特权执行上下文 |
| `CONFIG_XFRM_USER=y`、`CONFIG_INET_ESP=y`、`CONFIG_INET6_ESP=y`，有 `IpSecService` | 本机实测 | 支持研究 Android IPsec 页缓存原语；并不能证明补丁未回移 |
| `CONFIG_USER_NS` 未开；CFI、SCS 开启；SELinux develop=y | 本机实测 | 上游通用 Linux PoC 路径不直接适配；DFRoot 的 Android API 路线是与本机较接近的起点，但符号/布局仍未知 |
| 27U 120 的用户用上游 DFRoot 4.7 到 hook 超时，未取得 Root | [公开自述](source-review.md) | 不能把上游 release 当成本机 109 的既定成功方案；先做最小尝试并严格停止 |
| 32U 有实验记录，但无适配构建；修改蓝牙唤醒服务后曾出现电源键间歇失灵 | [公开自述](source-review.md) | 只作技术参考，不能直接搬脚本、偏移或 APK；蓝牙链不是第一选择 |
| 本机缺少 Android CMake、Podman/DDK；WSL 当前访问被拒，但 SDK/NDK/Java 存在 | 2026-12-17 主机只读检查 | 尚不能假定可离线复现完整 DFRoot + LKM；准备阶段先解决可信构建，不跳过审查 |

**结论等级**：内核配置与本机可访问的接口支持“值得验证”的判断；没有任何本机
运行时成功证据，也没有验证过某套材料在 109 上能完成桥接或加载模块。

## 2. 候选顺序

阶段 B2 更新：对当前 109，官方原包仍不能按原样运行；实际尝试与结果见
[最小变体说明](runtime-root-minimal-109.md)。它不经过内核模块/SU manager。

### 2.1 首选起点：上游 DFRoot 4.7 系列，但官方原包暂不能直接运行

必须区分两份源码：

- **正式 v4.7**：[官方 tag 的源码副本](../work/runtime-root/reference/DFRoot-v4.7/)，
  commit `49e992ef3c9f7ec03c8efea6e3cf552f7ec6a347`。其 `exp.c` 只尝试
  `/system/lib64/libc++.so` 的 ostream sentry hook。官方 `DFRoot_4.7.apk` 对应
  这个 tag，已下载、核对哈希并做签名验证，但**没有安装或执行**。
- **后续 master**：[research/DFRoot](../research/DFRoot/)，commit
  `7a6513a69ce4c1a90b68d857c26347bf166ffe10`。它比 v4.7 多一个 commit：
  `libc++.so` hook 选择失败时回退到 `libbase.so`。这没有 v4.7 release 资产，
  不能把它当作已下载官方 APK 的行为；若要用只能自己构建、审查并重新确认。

静态代码视图中的链路（v4.7）：

1. 管理 Activity 调用 Android `IpSecManager`，通过 loopback 创建 UDP 封装套接字、
   SPI 和 AES-CBC transform；native 以 `vmsplice`/`splice` 对只读文件页缓存做
   目标内容替换并核对写入。代码中的网络套接字目标是本机回环，不需要互联网。
2. `exp.c` 先替换 `/apex/com.android.runtime/bin/crash_dump64` 的页缓存为内置
   `splicehelper`，获得能打开 vendor 文件的桥接；再选 `android14-5.15` 的
   `dfroot.ko` 写入一个 vendor 共享库页缓存；随后为 `/system/lib64/libc++.so`
   写 hook 与恢复 trampoline。
3. native 创建孤儿进程，希望 init 回收时调用被改写的库函数；目标是在 init 的
   UID 0 上下文加载模块。`lkm/dfroot.c` 的设计目标是写 `selinux_state=false`、
   尝试绕过 DEFEX、调用 usermodehelper 后卸载，之后 native 等 `/dev/df*` 标记。
4. 到达 `bootstrap.c` 后，上游原版先调用 `set_partitions_ro()`：遍历
   `/dev/block/by-name`，对所有 `_a`/`_b` 以及 `super`、`misc`、`steady` 打开
   只读 fd 并执行 `BLKROSET`。随后它读应用偏好，`adopt_zygote_env()`，并调用所选
   SU manager 的 `libksud.so late-load --package-name ...`；若偏好开启
   `soft_reboot` 还会继续调用 `soft-reboot`。`disable_modules` 默认 false，但若
   为 true 会写 `/data/adb/modules/*/disable`。

**阶段 B 新发现阻止了原样安装：**

- `BLKROSET` 不写入分区内容，但会改变当前开机内的块设备只读状态，且目标集合包含
  `boot_a/b`、`dtbo_a/b`、`vbmeta_a/b`、`tvconfig_a`、`tvservice_a` 等受保护对象。
  它违反本项目“不要触碰保护块设备”的规则。官方 APK 原样运行**未获准**；需要在
  独立源码副本构建去掉此调用的变体并重新审查，或由用户在知道该行为后明确选择接受，
  不能静默放行。
- 官方 `bootstrap.c` 写给 `/data/user_de/0/df.root/`，并让 `libksud.so late-load`
  运行于特权域。它可能在 `/data/adb` 创建持久文件；尚未从运行时验证全部副作用。
  manager 自身声明 INTERNET、开机等权限；本阶段不启用其自动入口，也不把 manager
  安装等同于“持久 Root 已验证”。
- `BootReceiver` 在 v4.7 清单中初始为 disabled，需要主动打开。当前项目自建的
  `df.rootmin` 开机恢复组件与 bootstrap 看护属于已确认的持久化目标；上游
  manager 的 `Start at Boot`、`Auto Soft Reboot` 仍不启用。
- `exp.c` 的 `libc++.so` hook 在 27U 120 公开日志中超时；若在本机同样失败，
  v4.7 内置 `cleanup()` 会尝试恢复原页，但进程被卡住/崩溃时无法保证它执行。
  失败后不要循环或盲改偏移。后续 master 的 `libbase.so` 回退是否有效，本机未知。
- 源码显示 `popen(getprop)` 等调用是 native 以应用身份运行时做的只读查询，不等于
  已有 root。不要在文档中把日志自称的 SUCCESS 当 UID 0。公开 32U 最终检查也未见
  对应模块已加载，所以不要把“加载内核模块”当作已经成功的步骤。

阶段 B 已下载并核验的官方资产保存在 [work/runtime-root/README.md](../work/runtime-root/README.md)：
DFRoot v4.7 APK 哈希与 GitHub digest、APK v2 签名通过；tiann/KernelSU v3.3.1 APK
哈希与 digest、签名通过且包含 arm64 `libksud.so`。这些都是**下载/静态资料，未安装**。
第一选择仍是尽量从可审计源码生成运行时最小变体，确认去掉保护块设备操作、关闭所有
自动恢复、限制 Root 通道为回环；在这些满足并取得安装确认前，不执行候选。

### 2.1.1 当前 109 的最小变体（attempt 2 已成功取得 UID 0）

本机只读检查取得的两个事实改变了实施选择：

- 官方 v4.7 内嵌的 `android14-5.15` 模块 `vermagic` 为 `5.15.202-dirty`，本机运行
  内核为 `5.15.148-android14-11-g37010446f523`；本机 `CONFIG_MODULE_FORCE_LOAD`
  未设置且 `CONFIG_MODVERSIONS=y`。该模块预计无法通过 `insmod` 版本校验，未实际
  加载。详见[校验结果](validation-results.md) D13 和[最小变体说明](runtime-root-minimal-109.md)。
- attempt 1 曾选择本机 `init` 导入的 `libbase.so::LogMessageD1Ev`（“Untracked pid %d”
  路径中有调用），并在 2026-12-17 20:57 安装后启动一次。页缓存写入、读回验证和清理
  都成功，但 hook 超时，没有 `/dev/df`、没有 root shell；失败原因尚未最终确认。
- attempt 2 改为 `libbase.so::ShouldLog`。本机 `init` 导入该函数，并在其
  “Untracked pid %d” 路径中、构造 `LogMessage` 之前调用
  `ShouldLog@plt`（init 反汇编 0x171930）；它不依赖日志级别或析构函数是否到达。
  attempt 2 实际安装并启动一次后触发成功，设备回环 shell 返回 UID 0。

attempt 2 的设计是：保留 DirtyFrag 的 loopback IPsec 页缓存写入，只 patch
`/system/lib64/libbase.so` 的 `ShouldLog`；payload 在 init 主线程检查
`uid==0`/`tid==1`，创建 `/dev/df` 后，在子进程设置 `u:r:shell:s0` 并执行只监听
`127.0.0.1:2323` 的 shell。应用随后恢复 libbase 并读回校验。它不加载 LKM、不安装
SU manager、不写 `/data/adb`、不调用 `BLKROSET`、不改 SELinux enforcing。

成功目标明确限定为：同一 `boot_id` 下由该回环通道返回 UID/GID 0，SELinux 上下文为
`u:r:shell:s0`。这不是 init 域，也不是 Permissive；如果后续需要加载模块或 init 域
能力，该变体不满足，必须在触发前重新评估。attempt 1 已安装并启动一次并失败；
attempt 2 已按确认更新安装并启动一次，在当前开机内成功取得 UID 0（`u:r:shell:s0`、
Enforcing、全能力、同一 `boot_id`）。本阶段在取得 UID 0 后停止，没有持久化；root
shell 监听者、主机 ADB forward、`/dev/df` 和测试 APK 仍保留，清理需另行确认。

### 2.1.2 更高权限尝试的静态边界（Enforcing 下，历史）

2026-12-17 23:26 实测从现有 `u:r:shell:s0` root shell 写
`/sys/fs/selinux/enforce` 返回失败，logcat 报
`avc: denied { setenforce }`（`tclass=security`），随后仍为 Enforcing。离线 policy
中也没有任何域获得 `security:setenforce` allow，只有 neverallow/dontaudit。

随后离线构建了一个 init 域 shell 候选（versionCode 3，未安装）：它试图在
`ShouldLog` hook 中保留 init 域子进程，并把该 shell 连接到 shell 域 TCP relay。静态
复核发现该设计不可行：policy 有
`neverallow init file_type (file (execute_no_trans))` 和 fs_type 对应规则，而 init
执行 `/system/bin/sh` 时没有可用的
`typetransition init shell_exec process shell`。因此 init 不能在 Enforcing 下以
无转换 exec 派生 init 域 shell；它只能在本段 hook 代码仍在运行时执行脚本化的
init 域动作。该候选未安装、未触发。

要取得更高的交互式 root，需要另开高风险路径，例如加载能修改内核 SELinux 状态的
兼容内核模块，或解锁 Bootloader 后刷入 Magisk/KernelSU 类启动镜像；这些都需要
用户明确批准新的范围，并且目前没有可用的匹配模块或原厂启动镜像。

### 2.1.3 LKM 路径成功：Permissive + init 域（2026-12-18）

用户随后明确 Bootloader 无法解锁，要求继续尝试漏洞路径，并批准一次性 LKM 加载
测试。基于已取得的 DirtyFrag 页缓存写原语，适配后的 DFRoot 5.15 LKM 通过
crash_dump bridge 写入一个 `vendor_file` 模块的页缓存，再由 init hook 以
`vendor_modprobe` 执行 `insmod` 加载。最终 versionCode 7 变体成功：

- 当前 boot 的 `getenforce` 变为 `Permissive`、`enforce=0`；
- 现有 shell 域 root shell 可执行 `runcon u:r:init:s0 /system/bin/sh`，实际得到
  `CTX=u:r:init:s0`、`Uid: 0 0 0 0`；
- 与基线同一 `boot_id`、未重启；Bootloader 仍 locked，未刷写，未持久化。

此前版本失败原因：v4 的 App 域不能直接读 vendor 文件；v6 的 crash_dump bridge
在读取原页前未初始化 helper target。v7 修复后成功。成功时应用对 vendor 模块页缓存
的自动恢复失败，该残留和当前清理选项记录在
[校验结果](validation-results.md)与
[LKM 目录说明](../work/runtime-root/experiment-109-lkm/README.md)。

### 2.2 仅在上游失败并离线分析后：32U 定制桥接的适配

公开 [32U 文档](../research/redmi-gpro32u-root/skills/redmi-gpro32u-root/references/dirtyfrag-adaptation.zh-CN.md)
描述的定制链不是上游 release 的默认行为：它使用 `crash_dump64` 的页缓存桥接，
先改变 `MiBluetooth.apk` 内 DEX 方法的页缓存指令，使 HID 信息广播进入不同分支，
再到 `update_wakeup_rc.sh` 页面中放入受窗口长度限制的 payload，由
`bluetooth.wake_up_rc` 触发 `bt-wakeuprc`，最终得到 `uid=0`、`bt-wake-svc` 域。
没有公开该实验 APK，也没有 27U 109 的样本。

若进入此分支，最低研究前置：

1. 从本机实际只读副本取得 `/system_ext/app/MiBluetooth/MiBluetooth.apk` 等样本并
   记录 SHA-256，离线比较方法指令位置、ZIP 条目压缩方式、长度；不能抄 32U 偏移。
2. 取得本机 `update_wakeup_rc.sh` 的真实长度和窗口；普通 shell 读被拒，若只有利用
   成功后才能读取，就不能预先假设长度是 160。不要把“取不到”当成可以猜。
3. 先找不占用 `bt-wakeuprc` 或其它电源键/显示关键服务的可控 root 执行目标；若找不到，
   必须把修改蓝牙唤醒服务作为单独高风险确认，并保留真实 MAC 的行为验证。
4. payload 若要提供访问入口，仅可绑定设备回环地址，由现有 ADB forward 访问；
   不开放明文 Root shell 到局域网，不启动常驻回连，不写开机恢复入口。

这一步需要自己设计设备特定适配与撤销，不是“运行现成公开发布版”。任何动态偏移
或新二进制必须先静态审核、离线验证，再请求设备写入确认。

### 2.3 不优先的通用 Linux PoC

[dirtyfrag 上游 exp.c](../research/dirtyfrag/exp.c) 展示了 xfrm-ESP 与 RxRPC 两条路线。
其 xfrm 分支依赖 user namespace 和特定内核算法/命名空间可达；本机
`CONFIG_USER_NS` 未开。本机没有先验证 RxRPC 模块、内核补丁或 Android 上的路径，
所以不把它当作首条可用捷径，也不因版本旧就直接断定容易成功。

## 3. 进入活动阶段前的最小离线/只读工作

- 固定源版本、许可证、构建工具和产物 SHA-256；区分上游通用二进制与为本机构建的
  实验产物。没有来源/哈希不运行。
- 核查 `lkm/dfroot.c` 与 `bootstrap.c` 实际写入哪些路径、是否会在 `/data/adb` 写
  持久模块/自动启动、是否会让 Root 在重启后恢复。只保留当前开机的最小路径，
  能关掉的功能默认关闭；不能确认时先记录不确定而不假设。
- 静态检查待执行代码，确认没有网络回连、凭据读取、无关持久化、对受保护分区的
  直接写操作。这里关注最小化和用户设备安全，不把“隐藏/规避”设为验收。
- 在主机侧准备日志目录和记录模板；测试前记录原始普通 shell、UID/能力/SELinux、
  `boot_id`、uptime、当前 ADB 设置和已安装 package 列表的脱敏摘要。原始列表含
  设备标识时不入公开 docs。
- 设计每一步的退出条件与恢复方式，见[风险与回退](risk-and-rollback.md)。没有
  可描述的恢复办法时不运行该步。

## 4. 取得 Root 的判定

候选成功至少需要同一 `boot_id` 下，有来源可解释的 Root 执行通道返回
`uid=0(root) gid=0(root)`，并记录 `/proc/self/attr/current`、该进程 PID/启动方式、
`getenforce`、`uptime` 与当时的 `adb` shell 对照。仅：

- 看到 SELinux Permissive；
- 端口 2323 可连接；
- KernelSU manager 显示已安装/已授予；
- DFRoot 日志写了 `SUCCESS`；

都不足以单独证明目标 UID 为 0。若需要 `su` 路径，必须从实际 `su -c id` 之类获得
`uid=0` 的结果，并确认不是伪造日志或只读输出。取得证据后立即停止，不把运行时
成功扩展成“重启后仍有效”。普通重启、冷拔电五次、显示接口与蓝牙可靠性属于后续
持久化阶段，本次不宣称通过。

（2026-12-19 更新：跨重启持久化现已是当前目标，本节单次开机的 UID 0 验收标准仍
适用；跨重启验收与冷启动状态以 [AGENTS.md](../AGENTS.md) 和
[validation-results.md](validation-results.md) 为准。）


## 5. 受控 `su` 入口（2026-12-19 已实施）

用户要求的 `su` 没有采用 setuid 或写入 `/system` 的方式：`/data` 挂载带 `nosuid`，
而系统分区改动会扩大到启动/回滚风险。当前实现为：

- v14 bootstrap 把非 setuid 客户端 `su`（0755）和 `dfrootd`（0700）从自身内置副本
  安装到 root 拥有的 `/data/local/tmp/dfroot/`，并在 init 域启动 `dfrootd`。
- 客户端只通过 `/data/local/tmp/dfroot/ctl.sock`（Unix 域套接字）提交一条
  `/system/bin/sh` 命令或 shell 请求。服务每次连接用 `SO_PEERCRED` 检查 UID：UID 0
  和 2000 直接允许，其他 UID 只有在 root 所有、0600 的 `allow.uids` 中才允许。
- 获准子进程清空附加组、固定环境、去掉 `LD_*`/`ENV`，切换到 `u:r:shell:s0` 后才
  执行；切换失败就拒绝。交互模式通过客户端 PTY 和 `TIOCSCTTY` 保留作业控制。
- 服务只记录调用者 UID/PID/模式/退出码，不接受任意执行路径或文件操作。旧
  `127.0.0.1:2323` 无认证监听由 v14 移除，不自动恢复。
- 限制：普通 `adb shell` 的 PATH 不含 `/data/local/tmp/dfroot`；尚未提供图形授权、
  签名校验或第三方 root 库所需的 `/system/bin/su` 兼容路径。白名单按 UID 判断。
