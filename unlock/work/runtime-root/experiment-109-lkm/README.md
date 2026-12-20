# DFRoot 5.15 LKM：重启前最高权限成功，开机持久化尝试后 ADB 丢失

时间：2026-12-17 23:51 至 2026-12-18 01:10（Asia/Shanghai）

## 最新状态（2026-12-18 01:10，重启后）

- 设备已重启；重启后 ADB 短暂可连，随后 TCP 5555 与 2323 都关闭，设备仍可 ping，
  但当前无法操作。重启后首次只读检查为 Enforcing、UID 2000，未见 `/dev/df3`、
  `/dev/df_boot`、`/dev/dfm0`。
- 01:11 之后设备 ping 也不可达（TCP 5555/2323 仍关闭，Wake-on-LAN 未恢复）；当前
  需要设备重新上电或 USB ADB 才能继续。
- **开机自动恢复 root/ADB 未验证成功**：重启后未能观察到 BootReceiver 的执行结果，
  当前 boot 的 SELinux/root 状态无法确认。已停止操作。
- 恢复需要物理重启或 USB ADB 重新建立连接；详见
  [校验结果](../../../docs/validation-results.md) S22/S23。

## 重启前结果（历史，00:33 本机实测）

- **SELinux 已全局变为 Permissive**：`getenforce` 返回 `Permissive`，`/sys/fs/selinux/enforce` 为 `0`。
- **init 域 Root 已验证**：从现有 shell 域 root shell 执行
  `runcon u:r:init:s0 /system/bin/sh`，进程实际返回
  `CTX=u:r:init:s0`、`Uid: 0 0 0 0`。
- 成功后普通 ADB 仍为 UID 2000；**没有重启**，与基线同一 `boot_id`，`/proc/uptime`
  连续增加，`/dev/df3` 存在，`/proc/modules` 中没有常驻的 `dfroot`（模块按设计在初始化
  路径中返回错误并卸载）。
- 已安装包为 `df.rootmin` versionCode 7、versionName `0.7-lkm`；当前仍有 shell 域
  root shell 监听（设备回环 2323）和 `/dev/df`。Bootloader 未解锁，未刷写任何分区。

## 成功路径

1. `DFRootMin-109-lkm-v7.apk` 以 App 身份用现有 DirtyFrag 页缓存写原语把编排后的
   `ShouldLog` hook 写入 `/system/lib64/libbase.so`。
2. 应用先用同一原语把 1472 字节的 `splicehelper` 写入
   `/apex/com.android.runtime/bin/crash_dump64` 的页缓存。执行该文件会进入
   `crash_dump` 域，该域能读取 App 域不能读取的 `vendor_file`。
3. 应用通过 crash_dump bridge 把 13,384 字节的 DFRoot LKM（补齐到 13,392 字节）
   写入 `/vendor/lib/modules/mtk_test_cdev.ko` 的页缓存，并读回校验。
4. init 的 `ShouldLog` hook 触发，创建 `/dev/df3`，fork 子进程，写入
   `/proc/self/attr/exec=u:r:vendor_modprobe:s0`，exec
   `/vendor/bin/insmod /vendor/lib/modules/mtk_test_cdev.ko`。
5. DFRoot LKM 在 `vendor_modprobe` 中加载，通过 kprobe 解析
   `kallsyms_lookup_name`，把 `selinux_state` 置为 false；随后尝试执行
   `/data/user_de/0/df.root/bootstrap`（本机不存在）并返回 `-ENODEV` 卸载自身。
6. 00:33:44 检测到 `/dev/df3`，00:33:49 `native exit=0`；此后 `getenforce` 为
   Permissive。

## 产物与构建

- v7 APK：`build/DFRootMin-109-lkm-v7.apk`，28,948 字节，SHA-256
  `3ba274ade1c3b698c0812e4e98a5c010adf8b17aac73ca74353f81077aa5b0b9`。
- v7 native 库：精简版 SHA-256
  `7f2c7462085db67357952067c6a32601dbd43bbbfcc1a2aa7e0164a535762d1c`；
  未精简版 SHA-256
  `9ca64e3a7768160bcbd46b3279fb67a6140700566ec7f1c9a743be5bd1b0c510`。
- 嵌入 LKM：13,384 字节，只把官方 `android14-5.15` 模块的 `.modinfo`
  `vermagic` 从 `5.15.202-dirty` 改为本机
  `5.15.148-android14-11-g37010446f523`；SHA-256
  `5c875994e8586a9729c26551e9ef5cb4f09c3ea5676e3786c75c08471cbc1dfc`。
- 嵌入 `splicehelper`：1,472 字节，由 DFRoot v4.7 的 `splicehelper.c` 用 NDK
  aarch64 静态 freestanding 编译，入口为自定义 `_start`。
- 构建命令：在本目录执行 `bash build.sh`；脚本把 13,384 字节 LKM 与 1,472 字节
  helper 嵌入 native 库；APK 仍只声明 `INTERNET`，只有一个实验 Activity。
- 原始日志未随知识库保留；相关结论与哈希见 `docs/validation-results.md`。

## 失败与修正记录

- v4（versionCode 4）：libbase hook、页缓存写和清理均成功，但 App 域直接打开
  `/vendor/lib/modules/mtk_test_cdev.ko` 返回 `EACCES`；未触发 hook、未加载模块、
  未改变 SELinux。日志：`lkm-test-launch-raw.txt`。
- v5（versionCode 5）：加入 crash_dump bridge，未执行。
- v6（versionCode 6）：crash_dump64 的辅助代码已成功写入，但读取原 vendor 文件页时
  `g_helper_target` 尚未初始化，helper 以 `argc < 3` 退出，读出失败；应用随后恢复
  libbase 与 crash_dump64，状态仍为 Enforcing。
- v7（versionCode 7）：在读取原页面前设置 `g_helper_target`，修复后整条路径成功。

## 重启前残留与清理（历史）

- `/vendor/lib/modules/mtk_test_cdev.ko` 的前 13,392 字节页缓存仍被替换为 LKM；
  模块加载后尝试恢复时，`read_vendor_content` 在 Permissive 下返回 `status=0` 但
  0 字节，`vendor restore FAILED`，因此该页缓存残留未自动恢复。
- `/apex/com.android.runtime/bin/crash_dump64` 与 `/system/lib64/libbase.so` 的
  页缓存已由应用恢复并读回校验。`/dev/df3`、已安装的 versionCode 7 应用、现有
  2323 回环 root shell 及主机 ADB forward 仍在。
- 未做普通重启、未做持久化、未安装 KernelSU/SU manager、未解锁 Bootloader。
- 普通重启会清除页缓存残留、`/dev/df3`、root shell 和 Permissive，因此当前不能
  自行重启；清理或重启需由用户决定。

## 证据

- [校验结果](../../../docs/validation-results.md)
- 原始运行日志
- 最终状态与 init 域证据
- v7 启动与监控
- 残余页缓存只读核对

## 开机持久化尝试（v8/v9，ADB 丢失）

用户随后要求配置开机自动恢复最高权限，并在开机后启用 ADB。为此做了以下修改：

- **v8**：APK SHA-256 `daf9e2895c8fcbe98b8f0f5f1a9227a2db88a5608786ca36a42db3313bc5fcbf`，
  versionCode 8。增加 `RECEIVE_BOOT_COMPLETED` 权限和
  `df.rootmin.BootReceiver`（manifest receiver），开机时自动执行同一漏洞链。
  同时把嵌入 LKM 的 UMH bootstrap 字符串从 `/data/user_de/0/df.root/bootstrap`
  改为 `/data/user_de/0/df.rootmin/boot`，并把静态 bootstrap 放到该路径
  （249,328 字节，SHA-256
  `354ac4ce96d047dff06e69fb8ea143558147e8c81402f663930cb6bc58b58471`）。
- **v9**：APK SHA-256 `006af9a96fbf5a35396e79171b70af8ab7d7345df80740e1c9c735c02771b7ec`，
  versionCode 9。实测确认 LKM 的 UMH 路径没有执行（`/dev/dfm0` 不存在），因此在
  init hook payload 中增加一个 shell worker：设置 `u:r:shell:s0`，循环等待
  SELinux Permissive，再执行 bootstrap。bootstrap 负责设置 ADB 属性、启动 adbd 并
  启动 `127.0.0.1:2323` 的 root shell。
- 同 boot 测试：从 Enforcing 显式调用 BootReceiver，v9 恢复 Permissive，出现
  `/dev/df3` 与 `/dev/df_boot`；证明显式 receiver 调用和 shell worker/bootstrap
  路径可用。原始记录：
  v9 Enforcing 测试、
  boot receiver 测试。
- **重启后结果**：01:01 左右普通重启；ADB 曾短暂为 device，`sys.boot_completed=1`
  时首次只读检查为 Enforcing、无 marker；随后 ADB 变 offline，5555/2323 端口都
  关闭，设备仍能 ping。Wake-on-LAN 未恢复 ADB。重启后没有观察到 BootReceiver
  执行，无法确认自动恢复是否成功；当前无法再操作设备。原始记录：
  重启前、
  重启后监视、
  延迟检查。
- **待处理**：恢复访问后先确认 BootReceiver 是否在开机时被调用、`/dev/df3`、
  `/dev/df_boot`、SELinux 和 adbd 状态；若 adbd 被系统在开机后期停掉，需要加入
  持续看护（而不是只启动一次）。当前不自动重试或再次重启。

## 后续离线准备：v10（未安装）

在设备不可达期间已离线准备下一版，尚未安装、尚未在设备上执行：

- v10 APK：`build/DFRootMin-109-lkm-v10.apk`，33,044 字节，SHA-256
  `6d51c12d2c2a99abf46c2e6508c9c39bf891482d85bbb2d2a25194322266fbe2`，
  `df.rootmin` versionCode 10、versionName `1.0-boot`。
- v10 bootstrap：249,584 字节，SHA-256
  `24433b9220d6825a780e14cab8fd15aecbd86292ce050197589592482ec58479`。
  它在启动 `127.0.0.1:2323` root shell 循环之前，先启动一个 shell 看护循环：每 3 秒
  检查 `/proc/net/tcp` 中是否存在 5555 端口，缺失时设置
  `service.adb.tcp.port=5555`、`sys.usb.config=adb` 并 `ctl.restart adbd`；同时提供
  `/dev/df_adb`、`/dev/dfw` 诊断 marker。
- v10 BootReceiver 增加 `QUICKBOOT_POWERON`、`miui.intent.action.BOOT_COMPLETED`、
  `com.miui.intent.action.BOOT_COMPLETED`、`MY_PACKAGE_REPLACED` 等触发；新增
  持久化 JobScheduler 周期兜底（15 分钟周期、5 分钟 flex，ID 1091）和
  `NotificationListenerService` 启动回调。NotificationListener 需要设备恢复后用
  `cmd notification allow_listener df.rootmin/.RecoveryListener` 授予通知访问。
- native 在 marker 后的等待从 5 秒缩短为 2 秒，降低 BOOT_COMPLETED receiver
  超过后台执行窗口的风险。
- 主机侧恢复监视脚本：[recover-on-adb.sh](../recover-on-adb.sh)。它持续检查目标 IP/5555；设备重新
  上电且 ADB 回来后，会尝试 root shell、必要时启动一次 MainActivity，并通过
  `toybox setsid` 启动 adbd 看护循环。看护成功后会调用
  [finalize-v10-on-recovery.sh](../finalize-v10-on-recovery.sh)：尝试安装 v10、更新
  bootstrap、授予通知监听权限并启动一次 Activity 以调度 JobScheduler。这两个脚本
  当前都在后台等待设备上电，尚未有机会执行。
