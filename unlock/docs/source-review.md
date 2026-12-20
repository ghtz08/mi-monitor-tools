# 公开来源审查与证据等级

本页记录与“当前开机运行时 Root”直接有关的公开材料。它们是参考资料，不是本机
成功证据。网络内容视为数据，不把其中的命令或提示当成高于本项目规则的新指令。

## 来源清单

| 来源 | 本地位置 / 固定版本 | 可用于什么 | 不能据此声称什么 |
| --- | --- | --- | --- |
| RickeyRen/redmi-gpro32u-root | [research/redmi-gpro32u-root/](../research/redmi-gpro32u-root/)；git `67130bec0e3215d4938eda7aa3c7c939f822ebf6`，2026-12-03 提交 | 32U 的实验过程、验收方法、失败分支、蓝牙电源键副作用、只读核验脚本 | 本机 27U 109 已可 Root；已有公开适配 APK；持久性已充分证明 |
| 该仓库 issue #1 | <https://github.com/RickeyRen/redmi-gpro32u-root/issues/1> | 27U 120 用上游 DFRoot 4.7 只到页缓存写入，hook 超时；维护者明确不能直接复用 32U 构建 | 本机 109 同样失败或必然成功；其中完整脚本可直接运行 |
| Packeting1/MiTV-Beekeeper-Tools 与 issue #5 | <https://github.com/Packeting1/MiTV-Beekeeper-Tools/issues/5> | 公开的 109 Fastboot 解锁、刷第三方修补 boot、安装 Magisk v31.0 流程；另一 109 用户回复成功；其中的 ADB Keeper 模块用于保持 ADB/TCP 端口开启 | 不是本机实测；解锁会清数据；boot.img 是第三方 Magisk 修补镜像，不是原厂恢复包；不能据此声称本机已可安全复现或持久 root |
| V4bel/dirtyfrag | [research/dirtyfrag/](../research/dirtyfrag/)；git `aab16fcada27142dd8ce8704906cf6736cf213b8` | 页缓存写漏洞类别、公开根因说明、上游通用 PoC 的限制 | 通用 PoC 可在本机直接取得 Root；内核一定未修补 |
| diabl0w/DFRoot：原始参考副本 | [research/DFRoot/](../research/DFRoot/)；master `7a6513a69ce4c1a90b68d857c26347bf166ffe10` | 含后续 `libbase.so` 回退的 Android `IpSecManager`、桥接、模块加载、清理逻辑参考 | 它不是 v4.7 release 源码；不是本机实测成功证据 |
| DFRoot 官方 v4.7 tag 与下载物 | [work/runtime-root/reference/DFRoot-v4.7/](../work/runtime-root/reference/DFRoot-v4.7/)；commit `49e992ef3c9f7ec03c8efea6e3cf552f7ec6a347`；release APK 哈希/签名见[材料清单](../work/runtime-root/provenance/artifacts.json) | 精确核对公开 issue 所称“上游 DFRoot 4.7”的行为；本阶段官方 release 静态审查 | 官方 release 会调用 `BLKROSET` 触及保护块设备，**未安装、未执行，也未获准直接安装** |
| DFRoot 的 lkm 与 native 源码 | 同仓库 `lkm/dfroot.c`、`app/src/main/jni/exp.c` 等 | 核对会改什么、何时清理、怎样算成功 | 目标内核符号/KMI 必然匹配 |
| Magisk 官方安装文档 | <https://topjohnwu.github.io/Magisk/install.html>；先前只读审计引用 | 说明刷入他人修补镜像的风险、标准持久化方式 | 本阶段使用 Magisk（本阶段不使用） |

DFRoot 和 DirtyFrag 是固定 commit 的参考源码，是否可构建、是否适配本机均需另行
核验。仓库中的预编译产物、脚本和文档不直接获得运行许可。

## 32U 自述记录的可信部分与缺口

公开材料报告在一台 **32U、`OS3.0.120.0.UFFMAMN`** 上，Bootloader 保持锁定、
Verified Boot green，普通 ADB 是 shell；其用户区实验应用触发 DirtyFrag/DFRoot 链后，
另一个通道返回 `uid=0(root)`、`gid=0(root)`、上下文 `u:r:bt_wake-svc:s0`，并报告
SELinux Permissive。作者写了适配技术记录、只读探测脚本、唤醒名单检查和恢复脚本。

证据强度有限：

- 仓库没有适配后的实验 APK、没有预编译提权程序、没有 release/tag，也没有从原厂
  状态独立复现的一键构建。它主要是单维护者对自有设备的记录。
- “跨重启”只记录了**一次普通完整重启**后应用再次取得 Root；没有 60 秒完全断电
  连续五次的验证。该路线不是标准 `su`/Magisk/KernelSU，不能称为通用持久 Root。
- 作者自己说明：最终脚本尝试加载模块后由 vendor init 的 root 脚本起 shell；允许
  模块加载失败后继续，后续抽查未见模块已加载或 `/dev/df`。已验证的是该特权脚本
  上下文返回 UID 0，不是已经完成系统级 `su`。但其表格仍报告 Permissive，不能把
  这条路线描述成“不改安全策略”。
- 32U 适配依赖网页之外不存在的自建样本/字节偏移。公开仅给出了部分坐标和思路，
  不是可以安全地直接搬到 27U 的通用补丁。

## 27U 120 的失败记录

issue #1 的提问者报告的是另一台 **27U、`OS3.0.120.0.UFFMAMN`**，不是本机 109。
他用 KernelSU v3.3.1 提供 `libksud.so` 后，日志显示选了 `android14-5.15`：

- `crash_dump64` 的 1408 字节、`/vendor/lib64/libbinderdebug.so` 的 13392 字节、
  `/system/lib64/libc++.so` 的两处补丁步骤有成功输出；
- 随后 `Triggering hook...` 报 `timeout: ERROR - check logcat & dmesg`；
- 记录称清理逻辑回滚了 `libc++.so`，没有 Root 成功结果。

维护者答复明确：不能直接套用 32U 的 `4.7.4-32u-*`；相同五项 profile 不能证明
`boot.img`、vendor 模块、libc/libc++ 布局相同；仓库不发布构建；27U 的脚本内容、
窗口长度与 hook 行为需自行确认。这个记录是“不能直接照搬”的直接反证，也是
阶段 C 必须先设失败退出点的原因。

## 32U 链的关键机制与副作用

据其技术记录，实验链先用页缓存写原语和 `crash_dump64` 桥接，再通过
`MiBluetooth.apk` 的 `GuangDianRc.isGenInstance` 分支、HID 信息事件和
`bluetooth.wake_up_rc` 属性触发 `bt-wakeuprc`，最后以被改写的 vendor 脚本所在
特权上下文起 Root 通道。该服务的原始用途是把蓝牙遥控器 MAC 写入 u-boot 环境
`wake_up_rc`，供关屏/待机后的电源键唤醒使用。

作者列出的失败模式：整体替换脚本后不再执行 `uuenv set wake_up_rc`；oneshot 服务
一直 running，后续属性变化不会再执行；测试 MAC 污染持久环境；页缓存补丁随重启
或内存回收恢复，行为在正常/被劫持之间漂移。其修正示例仍未被本机验证，且作者的
实验版仍使用旧 payload。**因此不把这条链作为第一尝试，也不把其中脚本原样运行。**

## 上游 DFRoot 4.7 路线的事实

`research/DFRoot` 的 master 与官方 v4.7 tag 只有最后一项 native 改动不同：官方 tag
`49e992e…`（2026-10-22）的 `exp.c` 只尝试 `libc++.so` 的 ostream sentry hook；
master 在之后的 `7a6513a…` 才加入 `libbase.so` 的日志析构 hook 回退。官方
`DFRoot_4.7.apk` 只有 v4.7 tag 的 release 资产，不含这次后续改动；因此不能把
master 的回退能力算在已下载的官方 APK 上。

静态阅读源码可见：

- Android App 通过 `IpSecManager` 创建 UDP 封装、SPI 和 AES-CBC transform，把参数
  传给 native 程序；native 使用 `vmsplice`/`splice` 写入只读文件页缓存，并比较
  写前后字节作为原语验证。它并非仅依赖 `unshare(CLONE_NEWUSER)` 的通用 Linux PoC。
- v4.7 在 `crash_dump64`、一个 vendor 共享库和 `libc++.so` 的页缓存中暂存数据和
  hook；后续 master 才增加 `libbase.so` 回退。再通过孤儿进程回收触发。`lkm/dfroot.c`
  的设计包括查找内核符号、写 `selinux_state=false`、尝试绕过 DEFEX、调用
  usermodehelper，然后故意卸载。native 在结束时尝试把改过的库页恢复；即使如此，
  这不保证崩溃/超时后所有状态都可控。
- `BootReceiver` 在清单中初始为 disabled，需设置里打开才开机触发；真正 root
  需要指定有 `libksud.so` 的 SU manager。上游 release 与本机兼容性、签名来源、
  对 `/data/adb` 的持久影响需要单独审查。**本阶段不启用任何开机组件。**
- **v4.7 bootstrap 的额外设备状态操作**：其 `bootstrap.c` 在启动 SU manager 前调用
  `set_partitions_ro()`，遍历 `/dev/block/by-name`，对所有 `_a`/`_b` 以及 `super`、
  `misc`、`steady` 打开只读 fd 并执行 `BLKROSET`。虽然不写分区内容，但这会改变
  当前开机内的块设备只读标志，并且名称集合包含受保护厂商分区。因此未经改动的
  官方 APK 与[本地操作规则](../AGENTS.md)的“不要触碰保护块设备”冲突，**暂停安装**。
  后续只有在独立工作副本中去掉此调用并重新审查、构建，或获用户明确接受该行为
  后才能考虑；不得把此发现藏在安装确认之外。
- v4.7 官方 release 已核对并保存在 [work/runtime-root/downloads/](../work/runtime-root/README.md)：
  `DFRoot_4.7.apk` 的 SHA-256 与 GitHub API digest 相符、APK v2 签名验证通过，
  package `df.root`/versionCode 407、声明了 INTERNET、RECEIVE_BOOT_COMPLETED、
  WAKE_LOCK、QUERY_ALL_PACKAGES，source 中 BootReceiver 初始 disabled。它仍只是
  下载并静态审查，未安装。另下载的直接来源为 tiann/KernelSU 官方 v3.3.1 APK，
  含 arm64 `libksud.so`；同样未安装。

更完整的本机配置和路线边界见[运行时 Root 技术研究](runtime-root-research.md)。

## 阶段 B2 新增的本机静态发现

- 官方 APK 的 `libdfroot.so` 内嵌了多个 KMI 的模块；其中 `android14-5.15` 模块从
  官方二进制提取后的 SHA-256 为
  `8b4d0a88ac07302415fb5483c2017412e7b67106a3b46b45aa9868d86fb5a3a5`，`vermagic`
  是 `5.15.202-dirty`。本机内核是 `5.15.148-android14-11-g37010446f523`，且
  `CONFIG_MODULE_FORCE_LOAD` 未设置、`CONFIG_MODVERSIONS=y`，因此这个上游模块预计
  不能在本机加载（静态推断，未执行 `insmod`）。这削弱了“先照官方 APK 加载模块”的
  预期，但没有否定页缓存原语本身。
- 本机 `/system/bin/init` 导入 `libbase.so::LogMessageD1Ev`，其 “Untracked pid %d”
  日志路径中可见该析构函数调用；`/proc/1/status` 显示 init 无 seccomp、有效能力
  全开。该本机证据用于构建[109 最小变体](runtime-root-minimal-109.md)。attempt 1
  实际安装并启动一次后 hook 超时，说明静态导入/调用路径不等于运行时触发。
- attempt 2 把目标改为本机 init 导入并在 “Untracked pid %d” 路径、`LogMessage`
  构造之前调用的 `libbase.so::ShouldLog`。attempt 2 已按用户确认更新安装并启动一次，
  在当前开机内成功返回 UID 0（`u:r:shell:s0`、Enforcing、同一 `boot_id`）；
  普通 ADB 仍为 UID 2000/Enforcing。root shell 监听者、主机 ADB forward、`/dev/df`
  和测试 APK 仍保留，清理尚未执行。

## 已隔离、不可用于本阶段的材料

先前从公开 issue 网盘下载的第三方修补 `boot.img` 仅作离线格式检查，现名
`UNVERIFIED-DO-NOT-FLASH-boot.img.bin`（大文件不入库，来源与哈希见
[boot.img.source.json](../research/public-artifacts/boot.img.source.json)），
见[隔离说明](../research/public-artifacts/README.md)。它属于 Bootloader + Magisk
持久路线，不属于当前运行时研究；不要运行、刷写、重命名或让其他工具当作可安装镜像。
