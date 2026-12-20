# REDMI G Pro 27U Root 可行性审计（只读阶段）

审计日期：2026-12-17（Asia/Shanghai）  
目标：`adb -s 10.1.0.22:5555`  
工作目录：`D:\Projects\mi-monitor-unlock`

## 1. 结论

1. **没有取得 Root，也没有获得可执行的“受支持 Root 方案”。** 审计结束时目标仍为 `uid=2000(shell)`、零有效能力、SELinux `Enforcing`、Bootloader `locked`、Verified Boot `green`、动态分区和 Virtual A/B 开启。审计期间未重启，前后 boot identity 相同，uptime 连续增长。
2. **未找到小米官方为这台 `MiTV-MFFU1` 提供的解锁、开发固件或 Root 方法。** 小米面向 Mi TV/Box 的官方支持知识库明确说官方不提供 Root，也不向用户提供自助刷机包；这是 Mi TV/Box 类别的官方说明，不是小米中国针对本显示器的单独声明。
3. **存在一条技术上有根据、但尚未满足执行门槛的持久化候选：解锁 Bootloader 后刷入 Magisk 修补的 `boot`。** 一位公开的 27U 用户声称在与本机完全相同的 `OS3.0.109.0.UFFMAMN` 上成功，且其公开的修补镜像经离线静态检查确实带有本版本的构建标识和 Magisk 结构。但这是单用户自述、第三方镜像、需要清除数据的解锁，没有经过本机验证，也没有找到可独立核验的原厂完整恢复包。**现在不应把它当成可靠方案直接执行。**
4. **32U 的 DirtyFrag/DFRoot 运行时 Root 不适合直接移植到本机。** 原作者没有发布可从零复现的实验 APK；另一位 27U 用户在较新的 `OS3.0.120.0.UFFMAMN` 上试用上游 DFRoot，仍停在 hook 超时。该路线要靠内核漏洞改写页缓存并桥接到特权执行域；其上游 DFRoot 的公开代码还会加载内核模块，把 SELinux 置为 Permissive 并绕过 DEFEX。32U 适配实验自报 SELinux Permissive，且劫持了蓝牙电源键所依赖的 `bt-wakeuprc` 服务；公开记录已出现间歇性蓝牙遥控器电源键失效。它与“显示器正常使用优先”“不修改安全策略”直接冲突。本机只读证据也确认 `bt-wakeuprc` 服务耦合确实存在。
5. **当前没有经过本机证实的安全回退路径。** 普通 shell 无法读取 `boot_a` 一个字节（`Permission denied`）；没有找到该机型的官方完整固件；32U 作者还报告过 Windows Fastboot 枚举异常。继续做解锁或刷写前，必须先补齐原厂镜像、备份和救砖条件。

**建议：停在原厂状态。** 若仍要探索，优先把“Magisk 启动镜像持久化”作为受控候选，先解决原厂镜像与恢复问题；不要先在日常使用的显示器上尝试运行时内核漏洞。

## 2. 实机只读基线

所有访问目标的 ADB 调用均带 `-s 10.1.0.22:5555`。连接和版本检查也使用了该前缀。原始属性保存在 getprop-initial.txt（含设备标识，不宜公开转发）。

| 项目 | 实测结果 | 证据 |
| --- | --- | --- |
| 连接 | `device`；Google platform-tools ADB 1.0.41 / 37.0.1 | 命令输出 |
| 身份 | `uid=2000(shell) gid=2000(shell)`，上下文 `u:r:shell:s0` | id.txt |
| 进程能力 | `CapPrm=0`、`CapEff=0`、`CapBnd=0xc0` | capabilities.txt |
| 型号 | `MiTV-MFFU1`；`beekeeper`；品牌/制造商 xiaomi | getprop-initial.txt |
| 平台/指令集 | `mt9655` / `mt5877`；`arm64-v8a` 及 32 位兼容 ABI | 同上 |
| Android | 14 / API 34；安全补丁 `2025-07-05` | 同上 |
| 构建 | `OS3.0.109.0.UFFMAMN`；`user`；`release-keys` | 同上 |
| 构建日期/tag | `Tue Apr 14 15:02:22 CST 2026`；`t-apollo-dev-2101-cnu-mt9655-20-001-smnt-beekeeper-20260211-mtk19145-11` | hardware-build-identity-sanitized.txt |
| 内核 | `5.15.148-android14-11-g37010446f523`，`#1 SMP PREEMPT Wed Jan 21 07:48:07 UTC 2026`，aarch64 | uname.txt、kernel-version.txt |
| 页大小 | 4096 | page-size.txt |
| Bootloader/AVB | `ro.boot.bootloader=01.01.260414`；locked；green；verity enforcing；`ro.boot.avb_version=1.2`，而 `ro.boot.vbmeta.avb_version=1.1`（分别记录，未混写） | current-slot-props.txt |
| 槽位/动态分区 | 当前 `_a`；Virtual A/B true；dynamic partitions true；force_normal_boot=1 | getprop-initial.txt |
| SELinux | `Enforcing` | selinux.txt |
| Boot 原因 | `ro.boot.bootreason=reboot,powerloss` | hardware-build-identity-sanitized.txt |

补充的非敏感硬件标识为 `ro.boot.model_name=OTFCN1N_03_3F`、`ro.boot.product_id=otfcn1n`、`ro.boot.mcu_ver=mitv_om2f_v1007`。公开成功案例自述为 **G Pro 27U 2025**；这些值没有与公开案例进行设备级对照，因此不能据此断言两者是同一硬件批次。

### Root 现状

- `id -u` 为 2000；有效、许可、继承能力均为 0，不是通过给 shell 加能力得到的 Root。
- PATH 中没有 `su`；`/system/bin/su`、`/system/xbin/su`、`/vendor/bin/su`、`/debug_ramdisk/su` 在普通 shell 可见范围内不存在，见 su-search.txt。
- `/data/adb` 返回 `Permission denied`（root-dir-metadata.txt），所以不能把该目录下的探测结果当成“确认没有 Magisk/KernelSU”，只能确认当前 **未观察到 Root 证据**。
- 未运行 `adb root`、`su`、任何安装包、提权程序、KernelSU/APK，也未尝试使 `adbd` 以 root 运行。

### 只读安全检查发现的两个现状风险

1. `ro.adb.secure=0`、`init.svc.adbd=running`、`service.adb.tcp.port=5555`、`persist.adb.tcp.port=5555`；同时 `settings get global adb_wifi_enabled` 为 `0`，`adb_enabled=1`。即当前网络 ADB 已可直接连接且不要求电脑端授权密钥，GUI 的无线调试开关值并不能代表实际无保护监听状态。应按现有授权保持隔离网络；本次按要求没有改它。见 adb-settings.txt。
2. 根文件系统、`/vendor`、`/product`、`/system_ext` 均 `ro` 挂载；`/data` 是 `f2fs rw`，`/vendor/persist`、`/vendor/tvcertificate`、`uenv`、`uuenv` 等厂商路径为读写挂载。即便普通 shell 不能直接访问，未来任何 Root 工具拥有的写权限都足以触及这些数据，不能把“普通 shell 写不了”当成保护。见 proc-mounts.txt。

## 3. 实测分区与访问边界

by-name-links.txt 是完整的 `/dev/block/by-name` 列表。

| 逻辑名 | 内核设备 | 备注 |
| --- | --- | --- |
| `boot_a` / `boot_b` | `mmcblk0p26` / `mmcblk0p27` | 当前活动槽 `_a` |
| `dtbo_a` / `dtbo_b` | `mmcblk0p29` / `mmcblk0p30` | |
| `super` | `mmcblk0p31` | `/dev/block/mapper` 下有 system/vendor/product/system_ext 及 COW 映射 |
| `vbmeta_a` / `vbmeta_b` | `mmcblk0p33` / `mmcblk0p34` | 另有 `vbmeta_system_a/b`、`vbmeta_vendor_a/b` |
| `userdata` | `mmcblk0p42` | `/data`，约 23 GiB |
| `metadata` / `misc` / `cache` | `p28` / `p25` / `p32` | 真实存在的额外分区 |
| 无独立 recovery、init_boot、vendor_boot | — | by-name 未列出这些名字 |

受保护分区在 by-name 中实际可见的名字包括 `eeprom_a`、`factory_a_a`、`factory_a_b`、`persist`、`project_id`、`tvcertificate`、`tvconfig_a/b`、`tvservice_a/b`、`mboot_a/b`。**本次没有读取、写入、擦除、挂载或尝试解锁其中任何一个，也不应将它们纳入刷机、清理或“试验恢复”的操作集合。**

普通 shell 的 `boot_a` 节点是 `brw-rw---- root system`，且 shell 不在 system 组；`dd if=/dev/block/by-name/boot_a of=/dev/null bs=4 count=1` 返回 `Permission denied`、0 字节（boot-read-probe.txt）。`/proc/partitions` 也被拒绝。结论是：**当前无法用普通 ADB 备份启动分区或做可回滚的原厂镜像备份。**

已明确避开公开警告会触发 CFI 崩溃的 `/proc/utopia_mdb/xc` 调试节点，未执行任何针对它的读操作。

## 4. 公开证据独立审查

### 4.1 32U 运行时 Root：有技术记录，但不是可移植的现成方案

主要来源：

- [RickeyRen/redmi-gpro32u-root](https://github.com/RickeyRen/redmi-gpro32u-root)
- [该仓库 issue #1：27U 同固件（120）能否复用 32U 实验版](https://github.com/RickeyRen/redmi-gpro32u-root/issues/1)
- [V4bel/dirtyfrag](https://github.com/V4bel/dirtyfrag)、[diabl0w/DFRoot](https://github.com/diabl0w/DFRoot)

已克隆到 `research/` 供静态核对。公开仓库只有文档、核验脚本和恢复/检查脚本，**没有适配后的 APK、预编译提权二进制、可复现构建或 release/tag**。主要证据是维护者对一台自有 32U 的自述记录：

- 32U 120 上普通 ADB 仍可为 shell，通过用户区实验应用触发 DirtyFrag/DFRoot 后，在 `u:r:bt_wake-svc:s0` 的通道可读到 `uid=0(root)`；它没有解锁 Bootloader、没有刷 Magisk/KernelSU、没有安装可用 `su`。
- 唯一明确的持久性观察是**一次普通完整重启**后应用重新取得 Root；作者自己写的是“每次开机的结果仍以实测为准”。没有 60 秒完全断电连续五次的证据。
- 根因链是 DirtyFrag 页缓存写原语，再经 `crash_dump64`、MiBluetooth DEX 和 `bt-wakeuprc` 脚本页缓存桥接。上游 DFRoot 的公开代码还会向内核加载模块，在内存中把 SELinux 设为 Permissive、绕过 DEFEX，并调用 usermodehelper。32U 适配作者补充说最终脚本允许模块加载失败后继续，后来抽查未见对应模块已加载或 `/dev/df`，所以不能宣称它已实现 KernelSU 或系统级 `su`；但其验收表仍自报 Root 通道处于 Permissive 状态。这不是无副作用的一次性 `su`。
- 实验版本开启明文 TCP 2323 Root shell，并会尝试维护调试属性和 `adbd`。作者也建议不要用于共享网络，新实现宜改回回环/已授权 ADB 转发。
- 32U 作者修复建议明确承认：`bt-wakeuprc` 同时把真实遥控器地址写入 `uuenv wake_up_rc`；旧 payload 占用这个 `oneshot` 服务，可能让关屏后的遥控器电源键间歇失效，且作者自己的实验版仍使用旧 payload，需按该节重建才能彻底修正。
- **对本机 27U 109 的移植没有成功记录。** issue #1 是 27U 120：该用户报告安装了 KernelSU v3.3.1、上游 DFRoot 4.7，能完成页缓存写入，但在 `Triggering hook...` 超时，随后回滚 `libc++`；原帖明确说“未取得 Root”。32U 作者答复：不能直接用 `4.7.4-32u-*`，需要按 27U 重新适配，仓库不发布构建。本机是更旧的 `OS3.0.109.0.UFFMAMN`，不是该失败记录里的 120，更没有对应样本。

本机独立核对到的风险关联：`/vendor/etc/init/hw/init.mt9655.rc` 的 131–139 行确实定义了 `property:sys.boot_completed=1 && bluetooth.wake_up_rc=*` 时启动 `bt-wakeuprc`，命令是 `/vendor/bin/sh /vendor/bin/update_wakeup_rc.sh ${bluetooth.wake_up_rc}`，`oneshot` 且 `seclabel u:r:bt-wake-svc:s0`。普通 shell 读取该脚本被拒绝。见 bt-wakeup-init-context.txt 和 bt-wakeup-script-read.txt。

本机内核公开配置 kernel-config-selected.txt 显示：`CONFIG_XFRM_USER=y`、`CONFIG_INET_ESP=y`、`CONFIG_INET6_ESP=y`，存在 `android.net.IIpSecService`（ipsec-service.txt）；同时 `CONFIG_USER_NS` 未开、`CONFIG_CFI_CLANG=y` 且非 permissive、`CONFIG_SHADOW_CALL_STACK=y`、`CONFIG_STATIC_USERMODEHELPER=y`、`CONFIG_MODULE_SIG_FORCE` 未开、`CONFIG_SECURITY_SELINUX_DEVELOP=y`。这说明 DFRoot 选择 Android IpSec API 而不是要求 user namespace 的上游通用路径，以及利用可加载模块的路线在其自述里有技术解释；**配置面相符不等于证明此内核一定可被该链攻破，本次也没有执行任何原语测试。**

结论：32U 案例是有价值的漏洞与风险证据，但不是本机可立即采用的受支持持久 Root。在验收层面，它没有满足 UID 0 的本机证据、普通重启、五次冷启动、外设/显示功能和可靠撤销中的任何一项；相反，已有明确的功能退化记录。

### 4.2 持久化候选：Fastboot 解锁 + Magisk 修补 boot

关键线索是 [Packeting1/MiTV-Beekeeper-Tools issue #5](https://github.com/Packeting1/MiTV-Beekeeper-Tools/issues/5)：

- 提问者报告其 **G Pro 27U 2025**：`MiTV-MFFU1 / beekeeper / mt9655 / mt5877`、Android 14、`OS3.0.109.0.UFFMAMN`、同一内核，询问首次 Root 方法。其构建与本机的型号、系统构建、安全补丁和内核版本一致。
- 仓库维护者回复了一套方法（不是小米官方说明）：用 USB-A to USB-A 连接电脑，`adb reboot bootloader` 后 `fastboot flashing unlock`，**明确提醒会清数据**，再 `fastboot flash boot boot.img`，重启初始化，重新开 ADB，安装 Magisk-v31.0.apk 及其它模块。其 Google Drive 文件夹 `MiTV-MFFU1` 含 `boot.img`、Magisk、LSPosed 和 Zygisk-Next 压缩包，无官方签名或来源声明。
- 提问者随后回复“按照指导顺利完成 root 了”。这是**单用户自述**，没有贴 UID、bootloader 状态、重启或硬件测试记录；本机未复现，不能升级成“已证实”。

#### 对公开修补镜像做了仅本机的静态检查

从上述回复链接的公开 [Google Drive 文件夹](https://drive.google.com/drive/folders/1fxrBW1ZjEeSjIY_wJz736h9c9IhUyObY) 取得 `boot.img`，只写入本机工作区，未运行、未挂到设备、未刷入。为避免误用，文件已隔离为 `research/public-artifacts/UNVERIFIED-DO-NOT-FLASH-boot.img.bin`（大文件不入库，来源与哈希见 [boot.img.source.json](research/public-artifacts/boot.img.source.json)），并有 [禁止刷写说明](research/public-artifacts/README.md)。

| 检查项 | 结果 |
| --- | --- |
| 来源/大小 | Google Drive 文件页显示修改日期为 11 月 6 日；下载大小 78,643,200 字节 |
| SHA-256 | `0b72d127acece9678bfacbbff76883a4a62fb8cae33e676480b1299746b5e639` |
| 格式 | `ANDROID!`，传统 header v2，page size 2048；kernel 31,258,632 B；gzip ramdisk 20,245,624 B；DTB 654,192 B |
| ramdisk | 解压 57,065,412 B、504 个 cpio 条目；含 `.backup/.magisk`、`overlay.d/sbin/{magisk,stub,init-ld}.xz` 等 |
| Magisk 配置 | `KEEPVERITY=true`、`KEEPFORCEENCRYPT=false`、`RECOVERYMODE=false`、`VENDORBOOT=false`、`PREINITDEVICE=cache`、`SHA1=b58beabb942361d8a1504517460baf0714540215`（这是镜像内部备份标记，不是本次独立算出的原厂校验） |
| 内核标识 | 镜像内的 Linux version 字符串和编译时间与本机实机完全一致 |
| 系统标识 | ramdisk 的 `prop.default` / `system/etc/ramdisk/build.prop` 指向 `beekeeper`、`MiTV-MFFU1`、`OS3.0.109.0.UFFMAMN`、补丁 `2025-07-05`，构建日期与本机一致 |

结论：该文件**确实不是随机换名的镜像，也不像 32U 120 的镜像**；它显示了与当前 109 构建高度一致的静态标识，并带有 Magisk 修补结构。但静态相符并不是原厂签名或来源认证。它仍只来自第三方网盘，无法排除额外改动；而且 [Magisk 官方安装文档](https://topjohnwu.github.io/Magisk/install.html) 明确警告：Bootloader 必须解锁，**绝不要刷别人分享的已修补镜像，即使型号相同；应始终用自己设备对应的原厂 boot 镜像在本机修补**。因此该下载物保持隔离，不作为刷写材料。

#### 若条件补齐，这条路线为什么值得优先于运行时漏洞

Magisk 在启动镜像的 ramdisk 中驻留，正常掉电重启后会随原厂启动链重新加载，不依赖用户区应用被唤醒、电脑、ADB 命令或互联网。若严格使用本机原厂镜像自行修补并完成实测，它有潜力同时满足“真正持久化 Root”和第二类“冷启动自动恢复”，且无需后台漏洞守护进程。**这里说的是机制和潜力，不是本机已经实现或验收通过。**

但代价与未知仍很大：

- `fastboot flashing unlock` 是 Bootloader 状态修改，通常清除 userdata；会使 Verified Boot 不再保持现在的 locked/green。是否允许解锁及具体界面提示必须先以本机实测确认；不能把 27U 手机式 Mi Unlock 或其它型号经验套进来。
- `boot_a` 是实际启动分区，刷错镜像可能无法开机。即使 Magisk Bootloader 有 A/B 回退，也不应假设它能在本机可靠自动回退到 `boot_b`。
- 当前没有官方 stock boot 可对照或恢复；Magisk 的警告和 A/B OTA 都可能让 Root 丢失或被覆盖，后续升级/降级策略未知。
- 公开自述没有证明 HDMI、DP、4K 高刷、HDR、Mini LED 分区控光、VRR、蓝牙、OSD、NS2、Windows 多屏或待机唤醒在解锁/刷入后仍正常。

### 4.3 官方支持、恢复固件与备份/救砖

- 小米官方支持（马来西亚英文站点，Mi TV/Box 类别）：[How to ROOT the Mi TV/Box? Does it support ROOT?](https://www.mi.com/my/support/article/KA-07825/) 写明 “Mi TV and Mi Box officially do not provide ROOT method.”，并提示 Root 可能影响稳定性及保修认定。
- 小米官方支持（新加坡英文站点，Mi TV/Box 类别）：[How to flash the Mi TV/Box? Does it support flashing?](https://www.mi.com/sg/support/article/KA-07820/) 写明所有电视/盒子型号不支持用户自行刷机、官方不提供刷机包，系统异常应申请售后。这是**类别级政策**，不是 `MiTV-MFFU1` 的型号专属文档，也不是中国区条款原文。它足以反驳“官方已公开提供本机刷机包/解锁 Root 方案”的假设，但不能替代向小米售后确认本机的实际维修流程。
- 没有找到小米官方发布的 `MiTV-MFFU1 / beekeeper`、`OS3.0.109.0.UFFMAMN` 完整恢复固件、独立线刷包或可下载原厂 `boot.img`。包名 `com.xiaomi.mitv.upgrade` v1.5.2 只能说明存在系统更新应用，不能证明公网可取得恢复镜像（updater-version.txt）。
- 本机只有内置更新器，没有已解锁 Bootloader、可用的自定义 Recovery/TWRP 或可用的分区级备份。`cmd oem_lock help` 返回 `No shell command implementation.`（oem-lock-help.txt）；这不等于 Bootloader 绝对拒绝 Fastboot，只说明该 Java shell 命令无法提供证据。
- [小米官网 G Pro 27U 产品页](https://www.mi.com/redmi-monitors/g-pro-27u)把“原厂整机保修/上门服务/以换代修”作为售后内容，但不能据此保证解锁或改机后仍保、保证提供原厂镜像或保证现场能恢复。未联系小米客服，因此“是否可购买/申请恢复服务”仍是未核实项。
- 对 32U，公开作者说其 `fastboot devices -l` 当时没有列出目标，Windows 的 Code 43 节点甚至断线后仍在，不能当作枚举成功；27U 唯一成功线索明确要求 USB-A to USB-A。因此本机是否能稳定进入 Fastboot、能否被 Windows 工具识别、解锁后能否回锁/恢复，都需要在隔离维护窗口单独验证。**本次未重启、未进 Fastboot、未安装驱动、未碰引导配置。**

## 5. 验收对照

| 验收项 | 当前状态 |
| --- | --- |
| Root UID 0 | 未取得；实测 UID 2000、零有效能力 |
| 普通重启后正常 | 未实施 Root，未重启验证 |
| 断电 60 秒后重新通电 ×5 | 未实施 |
| 无电脑、无网络独立运行 | 未实施；无可用现成持久方案 |
| HDMI / DisplayPort / 4K 高刷 / HDR / Mini LED / VRR | 本次只读审计未做物理功能验收，不宣称通过 |
| 蓝牙遥控器及电源键 / OSD / NS2 / Windows 多屏 / 待机唤醒 | 同上；且已确认厂商 `bt-wakeuprc` 是运行时 Root 方案的直接风险点 |
| 可靠撤销和恢复 | 未建立；缺少原厂 boot/完整恢复包，不能声称可无损回滚 |

## 6. 下一步建议（等待明确确认）

1. **默认方案：不继续改机。** 现有 Root 风险高于可靠恢复能力，不满足“显示器正常使用优先”。
2. 若要继续，先补齐三项硬门槛，均无需现在修改显示器：
   - 确认这台 27U 的具体年份/硬件版本（公开成功自述是 2025 款，本机只读属性无法可靠判定年份）及可接受“解锁清空数据”的风险；
   - 从可核验的官方渠道取得**精确匹配本机 109 构建和当前 bootloader 的原厂 boot 镜像/完整恢复材料**，或先确认售后能在解锁/刷坏后恢复，并确认回锁条件；
   - 在确认重启/进 Fastboot 的前提下，验证 USB-A to USB-A 的 Fastboot 识别，先建立原厂备份，再只考虑由本机 Magisk 修补自己的原厂 boot。
3. 只有三项通过后，才会另行给出具体操作、数据备份、刷写范围、回退步骤和风险，等待再次明确同意才执行任何状态变更。**不要先解锁，不要先装 32U 的实验包，不要刷网盘里的已修补镜像，不需要安装 LSPosed/Zygisk-Next 等额外模块来验证 Root。**

## 7. 本次操作边界与可复查材料

未执行：`adb root`、`adb remount`、`adb disable-verity`、`adb reboot`、`adb install/push`、`settings put`、`setprop`、`fastboot`、任何设备端脚本执行、任何分区读取成功后的复制或写入、任何网络监听或端口扫描。读取 `/dev/block` 仅尝试了明确只读的一字节丢弃测试且被拒绝。未升级/降级 HyperOS，未改无线 ADB。下载的公开研究文件只存在于本机 `research/`，其中可疑镜像已用 `UNVERIFIED-DO-NOT-FLASH` 文件名隔离。

- 只读实机原始输出：evidence/
- 公开仓库静态副本：[research/redmi-gpro32u-root/](research/redmi-gpro32u-root/)、[research/DFRoot/](research/DFRoot/)、[research/dirtyfrag/](research/dirtyfrag/)、[research/magisk-src/](research/magisk-src/)（只读了所需定义）
- 公开 boot 镜像的来源元数据：[boot.img.source.json](research/public-artifacts/boot.img.source.json)
- 最终设备状态：final-state.txt：仍 `uid=2000`、Enforcing、locked、green、boot_completed=1，boot identity 与审计开始相同。
- 本机工作区一开始被 Windows 权限挡住，DSH 的文件权限诊断工具验证并修复了本机工作区权限；它只改 Windows 文件夹权限，不涉及目标显示器。恢复记录在 `D:\Projects\dsh-acl-recovery-mi-monitor-unlock\`。
