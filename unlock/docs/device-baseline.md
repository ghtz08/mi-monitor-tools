# 设备只读基线

来源：2026-12-17 的只读 ADB 检查；原始输出未随知识库保留。
以下数值来自当时的只读检查记录，不是从用户描述直接抄录。

## 已实测身份与构建

| 项目 | 实测值 | 证据 |
| --- | --- | --- |
| ADB 目标 | `10.1.0.22:5555`；`get-state=device` | 初次会话命令结果 |
| 主机 ADB | Google platform-tools，ADB 1.0.41 / 37.0.1；PATH 还含 scrcpy 自带 ADB，因此后续应使用完整 Google 路径 | 初次会话命令结果 |
| 型号 / 代号 | `MiTV-MFFU1` / `beekeeper` | getprop-initial.txt |
| 平台 | `ro.boot.hardware=mt9655`、`ro.board.platform=mt5877`、`ro.hardware=mt9655` | 同上 |
| ABI | `ro.product.cpu.abi=arm64-v8a`；兼容 `armeabi-v7a, armeabi` | 同上 |
| Android / 补丁 | 14 / API 34；`2025-07-05` | 同上 |
| 系统指纹 | `xiaomi/beekeeper/beekeeper:14/UQ1A.240105.004.A1/OS3.0.109.0.UFFMAMN:user/release-keys` | 同上 |
| 类型 | `ro.build.type=user`、`ro.build.tags=release-keys` | 同上 |
| 构建日期 | `ro.build.date=Tue Apr 14 15:02:22 CST 2026` | hardware-build-identity-sanitized.txt |
| 平台 tag | `t-apollo-dev-2101-cnu-mt9655-20-001-smnt-beekeeper-20260211-mtk19145-11` | 同上 |
| 内核 | `5.15.148-android14-11-g37010446f523`；`#1 SMP PREEMPT Wed Jan 21 07:48:07 UTC 2026`；aarch64 | uname.txt、kernel-version.txt |
| 用户可见页大小 | `getconf PAGE_SIZE=4096` | page-size.txt |

补充的非敏感启动标识：`ro.boot.model_name=OTFCN1N_03_3F`、
`ro.boot.product_id=otfcn1n`、`ro.boot.mcu_ver=mitv_om2f_v1007`、
`ro.boot.panel_type=lcd`、`ro.boot.platform_id=1380`。这些不等同于购买年份或
独立 SKU 的证明；与公开 2025 款案例的硬件批次对应关系未验证。

## 启动与安全状态

| 项目 | 实测值 | 证据 |
| --- | --- | --- |
| Bootloader | `ro.bootloader=01.01.260414`；`ro.boot.vbmeta.device_state=locked` | getprop-initial.txt、current-slot-props.txt |
| Verified Boot | `green`；`ro.boot.veritymode=enforcing` | current-slot-props.txt |
| AVB 属性 | `ro.boot.avb_version=1.2`；`ro.boot.vbmeta.avb_version=1.1`，二者分别记录 | 同上 |
| 槽位 | `ro.boot.slot_suffix=_a`；`ro.virtual_ab.enabled=true`；`ro.boot.force_normal_boot=1` | getprop-initial.txt |
| 动态分区 | `ro.boot.dynamic_partitions=true` | 同上 |
| SELinux | `Enforcing` | selinux.txt |
| 最近启动原因 | `ro.boot.bootreason=reboot,powerloss` | hardware-build-identity-sanitized.txt |

## 普通 ADB 权限基线

- `id`：`uid=2000(shell) gid=2000(shell)`，SELinux `u:r:shell:s0`。
- `/proc/self/status` 中 `CapInh=0`、`CapPrm=0`、`CapEff=0`、`CapAmb=0`；有效能力为零。
  证据：id.txt、capabilities.txt。
- PATH 中无 `su`；在普通 shell 可见范围内 `/system/bin/su`、`/system/xbin/su`、
  `/vendor/bin/su`、`/debug_ramdisk/su` 不存在。`/data/adb` 列举被拒绝，不能由此
  断定其中没有文件；只能记为“尚无 Root 证据”。证据：
  su-search.txt、root-dir-metadata.txt。
- `/proc/partitions` 读取被拒绝，`/proc/modules` 可列前若干行；内核配置可从
  `/proc/config.gz` 读取。见 kernel-config-selected.txt。

## 分区与保护边界

完整的 by-name 符号链接来自 by-name-links.txt。

| 名称 | 设备 | 说明 |
| --- | --- | --- |
| `boot_a` / `boot_b` | `mmcblk0p26` / `mmcblk0p27` | 当前 `_a`；本阶段不写 |
| `dtbo_a` / `dtbo_b` | `mmcblk0p29` / `mmcblk0p30` | 本阶段不写 |
| `super` | `mmcblk0p31` | mapper 中有 system/vendor/product/system_ext 与各 COW 映射 |
| `vbmeta_a` / `vbmeta_b` | `mmcblk0p33` / `mmcblk0p34` | 另有 `vbmeta_system_a/b`、`vbmeta_vendor_a/b` |
| `userdata` | `mmcblk0p42` | `/data`，约 23 GiB |
| `metadata` / `misc` / `cache` | `mmcblk0p28` / `p25` / `p32` | 运行时写页缓存不等于可清理这些分区 |

未发现独立 `recovery`、`init_boot`、`vendor_boot` by-name 项。受保护名称实际包括
`eeprom_a`、`factory_a_a`、`factory_a_b`、`persist`、`project_id`、`tvcertificate`、
`tvconfig_a/b`、`tvservice_a/b`、`mboot_a/b`；另有 `uenv`、`uuenv` 在挂载表出现，
同样不得作为试验写入目标。不要对它们做读改写来“修砖”或“恢复”。

普通 shell 下 `boot_a` 节点模式为 `brw-rw---- root system`，shell 不属于 system 组；
只读一字节丢弃测试 `dd if=/dev/block/by-name/boot_a of=/dev/null bs=4 count=1`
返回 `Permission denied`、0 字节。见 boot-read-probe.txt。
所以本阶段没有可用的原厂 boot 备份；也不需要为本阶段刷写准备该备份。

## 当前可读的运行时线索

- `android.net.IIpSecService` 在 `service list` 中存在，
  ipsec-service.txt；上游 DFRoot 的 Android API 路线使用
  `IpSecManager`，不等同于需要 `CONFIG_USER_NS` 的通用 Linux PoC。
- `/proc/config.gz` 的选定项见 kernel-config-selected.txt：
  `CONFIG_XFRM_USER=y`、`CONFIG_INET_ESP=y`、`CONFIG_INET6_ESP=y`、`CONFIG_MODULES=y`、
  `CONFIG_KPROBES=y`、`CONFIG_SECURITY_SELINUX_DEVELOP=y`、
  `CONFIG_MODULE_SIG_FORCE` 未开；同时 `CONFIG_USER_NS` 未开，`CONFIG_CFI_CLANG=y`
  且 `CONFIG_CFI_PERMISSIVE` 未开，`CONFIG_SHADOW_CALL_STACK=y`、
  `CONFIG_STATIC_USERMODEHELPER=y`。这些只说明配置面，不能证明该漏洞链在本机可用。
- `/vendor/etc/init/hw/init.mt9655.rc` 的 131–139 行存在 `bt-wakeuprc`：它由
  `sys.boot_completed=1 && bluetooth.wake_up_rc=*` 触发，`oneshot`，以
  `u:r:bt-wake-svc:s0` 执行 `/vendor/bin/sh /vendor/bin/update_wakeup_rc.sh ${bluetooth.wake_up_rc}`。
  见 bt-wakeup-init-context.txt。普通 shell 读取该
  vendor 脚本被拒绝，见 bt-wakeup-script-read.txt。
  这条服务同时是蓝牙遥控器唤醒名单的更新通道，不能把它当普通无害落点。

## 既有安全现状（未修改）

- `ro.adb.secure=0`，ADB 5555 已运行且无需电脑端授权密钥；`adb_wifi_enabled=0` 但
  `service.adb.tcp.port=5555`、`persist.adb.tcp.port=5555`，`adb_enabled=1`。
  见 adb-settings.txt。这是既有状态，任何实验不要
  扩大监听面，也不要在共享网络操作。
- `/system`、`/vendor`、`/product`、`/system_ext` 为只读挂载；`/data` 为 f2fs rw，
  `/vendor/persist`、`/vendor/tvcertificate`、`uenv/uuenv` 等为 rw。完整挂载见
  proc-mounts.txt。不要以挂载属性为理由碰保护数据。

## 尚未验证

- 27U 具体购买年份/硬件批次与公开成功自述的 2025 款是否相同。
- 本机 109 构建上任何 DirtyFrag/DFRoot 运行时链是否能取得 UID 0。
- Fastboot 是否可枚举、是否允许回锁；本阶段不使用 Fastboot，故不测试。
- 任何 Root 后的显示、刷新率、HDR、分区控光、VRR、音频、HDMI/DP、蓝牙、OSD、
  NS2、待机唤醒或长期稳定性。既有审计没有做物理功能验收。
