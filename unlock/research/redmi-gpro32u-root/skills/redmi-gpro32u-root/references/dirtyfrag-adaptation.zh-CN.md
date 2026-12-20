# DirtyFrag / DFRoot：32U 固件适配笔记

目标为 `OS3.0.120.0.UFFMAMN` 的 32U，Android 14，内核 `5.15.148-android14-11-g37010446f523`。这是实测链路的技术记录，未把实验 APK 整理为可从零独立构建的发行版。文件位置、偏移、模块或触发条件都应在自己的同版系统上离线核对。

## 1. 固定输入，先验证原语

- 从与显示器完全一致的官方 OTA 提取原始镜像和 vendor 文件，记录 SHA-256。实测原始 `boot.img` 为 78,643,200 字节，SHA-256 为 `2da03026766b4fbf4d01f468a8b3d7f5b9572ee0f546cd0ce683d043b4483e42`，仅作离线对照，本路线不刷写它。
- 对照 [DFRoot 源码基线](https://github.com/diabl0w/DFRoot/commit/7a6513a69ce4c1a90b68d857c26347bf166ffe10) 和 [DirtyFrag 上游研究](https://github.com/V4bel/dirtyfrag)。本机所用的 `4.7.4-32u-*` 是实验版本名，不是建议寻找的上游发行版。
- 该内核的 `CONFIG_XFRM_USER`、`CONFIG_INET_ESP` 与 `CONFIG_INET6_ESP` 都是 `y`，系统可见 `android.net.IIpSecService`。这支持选择 DirtyFrag 的 ESP 路线；仅凭内核版本或这些配置不能排除补丁回移。GhostLock 在这台内核上找到了可疑原语，但缺少 BTF 及所需偏移，没有用它取得 root。
- 上游的缓存写入是原语，后续要选能执行、能触发的目标。我们的桥接实验使用 `crash_dump64` 的页缓存和 `splicehelper`，然后写入 vendor 脚本的页缓存。旧的 `mtk_logwrapper` 变体把当时的进程 PID 编进程序，跨重启会卡住；最终的开机恢复流程不等待这个 PID。

## 2. 用标记验证真正的 root 执行域

在该版 `/vendor/etc/init/hw/init.mt9655.rc` 中，`sys.boot_completed=1` 且 `bluetooth.wake_up_rc` 触发时，会启动一次 `bt-wakeuprc`。它通过 `/vendor/bin/sh` 运行 `/vendor/bin/update_wakeup_rc.sh`，域为 `u:r:bt_wake-svc:s0`。

第一次只替换该脚本的页缓存内容，写一个标记：

```sh
#!/vendor/bin/sh
id >/mnt/vendor/tmp/gpro32u-id
cat /proc/self/attr/current >/mnt/vendor/tmp/gpro32u-context
```

这是目标脚本的**内容示例**，不是向只读 vendor 分区复制文件的命令。实验的原脚本窗口为 160 字节：用 LF 换行，并在末尾用注释补到目标窗口，不越界；写前验证大小和内容，写后验证补丁进入预期目标。只看到写入成功还不够。清除自己的旧标记再测，触发后实际读到新标记的 UID 0 和 `bt_wake-svc`，才通过。普通 ADB 没权限读取时，用受控的日志或标记检查方式验证，不要用扩大目录权限来猜测。

## 3. 让属性真正更新

仅重启 MiBluetooth 并不能让 init 重跑脚本。日志显示它读取并重用了相同的遥控器列表，属性没有产生新的变化。实测方案先改变广播接收端的识别分支，再给该包一个受控的测试事件：

| 阶段 | 这台 32U 的证据与验收 |
| --- | --- |
| 定位接收端 | 目标 APK 为 `/system_ext/app/MiBluetooth/MiBluetooth.apk`。离线检查 `RcManager$1.onReceive` 对 `HID_INFO` 的处理，以及 `GuangDianRc.isGenInstance` 的判定。 |
| 核对页缓存窗口 | 本样本的 `classes.dex` 是 ZIP 内可直接定位的条目，数据从 `0xf5c` 开始；`isGenInstance` 指令偏移为 DEX 内 `0x2fc0d8`，合计 APK 偏移 `0x2fd034`。适配把该方法改为返回真。先检查原指令、条目存储方式与长度；偏移只是实测样本坐标，不能盲写。 |
| 发送测试事件 | 等蓝牙服务就绪，把 `android.bluetooth.input.profile.action.HID_INFO` 发给 `com.mi.bluetooth`，携带测试用的本地管理地址作为 `BluetoothDevice.EXTRA_DEVICE`，让属性值不同于前一次；实验也传入设备 PID/VID 参数。不要删除真实遥控器配对来制造变化。 |
| 确认执行 | 顺着日志检查接收、地址保存、属性更新与 init 服务；最终核对新标记。广播发出、页缓存修改或软件界面显示成功，任何一项都不足以作为 root 证据。 |

如果只见到页缓存写入而没有新标记，先查进程是否读取了补丁后的指令、事件是否被包接收、属性值是否真的改变。做有次数上限的重试，不要循环重启系统服务或改真实遥控器地址。

## 4. 把验证过的执行域用于 root，再验证恢复

本机实测顺序为：MiBluetooth DEX 页缓存阶段 → 模块兼容阶段 → 脚本页缓存阶段 → 新的 HID 事件 → 单独验证 UID。最早试了 `edma.ko`，后改为 `mtk_test_cdev.ko`，对应 DFRoot 的 `android14-5.15` KMI；实测 APK 用这个阶段的日志作为进入触发步骤的门槛。最终实验脚本先尝试加载模块，再由 **vendor init 的 root 脚本**启动测试 shell。脚本允许加载失败后继续；后来抽查时未见对应模块已加载，也没有 `/dev/df`。能够确认的是这个脚本的 shell 返回 UID 0，不能据此宣称 KernelSU、兼容模块加载或系统级 `su` 已实现。

手动阶段通过后，应用才加入开机回调。实测版保留标准 Android 和小米启动事件，同时使用获得通知访问权限的 `NotificationListenerService` 在系统绑定时启动一次恢复。它等蓝牙可用，重新走上述缓存阶段和属性触发，再处理 ADB 守护。页缓存不会跨重启保留，保留的是用户区应用和它的启动资格。实测没有依靠替换原厂桌面。

每次实验保留一份可脱敏的结果：原始镜像哈希、适配版本、写入阶段、标记 UID 和 SELinux 域、外部 shell 的 UID、重启前后 `boot_id` 是否变化。完整的连接、验收与撤销见[主教程](root-guide.zh-CN.md)。

注意：这个宿主服务同时维护蓝牙遥控器的唤醒名单，payload 不能只负责起 shell，见下一节。

## 5. bt-wakeuprc 同时是蓝牙电源键的唤醒名单通道

这一步容易被忽略：`update_wakeup_rc.sh` 不只是一个能被 init 以 root 执行的脚本，它还是这台机器上 `uuenv wake_up_rc` 的写入者。`sys.boot_completed=1` 且 `bluetooth.wake_up_rc` 有值时，init 以 `u:r:bt_wake-svc:s0` 运行 `bt-wakeuprc`（`oneshot`），脚本把属性里的 MAC 列表写成 u-boot 环境里的 `wake_up_rc`。关屏或待机后蓝牙遥控器的电源键能不能唤醒，取的就是这份列表；BT 驱动侧对应 `/sys/devices/virtual/stpbtfwlog/stpbtfwlog/rclist`，实测两处指向同一个地址。

拿这个服务当 root shell 宿主，会顺带破坏这条通道，而且失效是间歇的：

- **原逻辑被整体替换**：`uuenv set wake_up_rc` 不再执行，MCU 里保留上一次的值。换遥控器或重新配对后，旧地址不会更新。
- **oneshot 被占死**：`nc -L` 让服务主进程永不退出，init 一直认为它在 running；之后 `bluetooth.wake_up_rc` 再变化，`start bt-wakeuprc` 是 no-op，脚本再也不会跑。
- **测试地址污染**：为了让属性发生变化而广播的测试地址（实测是 `02:11:22:33:44:*` 这类本地管理地址）会进入属性。某次开机如果原脚本在补丁生效前执行，这些地址就会被写进 uuenv，真实遥控器不在名单里。
- **页缓存易失**：重启或内存回收后脚本恢复原样，行为在“被劫持/正常”之间漂移，所以现象是“有时候”。

payload 要自己把这几种情况补上。下面这段实测 155 字节，控制在原脚本 160 字节的窗口内：先把 `;` 换成 `@`，按 `02:` 前缀去掉测试地址，写回 uuenv；shell 用 `setsid` 脱离服务进程组，脚本随即结束，oneshot 回到 stopped，下一次属性变化还能再触发。末尾按实际窗口用 `#` 注释补齐。

```sh
#!/vendor/bin/sh
uuenv set wake_up_rc "$(echo $1|sed 's/;/@/g;s/02:[0-9A-Fa-f:]*@//g')"
setsid nc -p2323 -L /vendor/bin/sh -l </dev/null >/dev/null 2>&1 &
```

要点：

- `02:` 前缀是按这台机器实测的测试地址写的；实验应用换了地址前缀时要同步改过滤条件。
- `setsid` 的后台进程是否会被 init 回收要本机实测。连接 2323 能拿到 UID 0、同时 `init.svc.bt-wakeuprc` 回到 `stopped`，才算通过。
- 触发端广播测试地址后应把 `bluetooth.wake_up_rc` 写回真实列表。属性值不要长期保留测试地址，否则别的消费者（包括修好后的脚本）会把它当成真实名单。注意 `property_service` 会按调用者的 SELinux 域检查，从 `bt_wake-svc` 写这个属性会被拒绝（实测 `error code: 0x18`），需要从 init 域写：`runcon u:r:init:s0 setprop bluetooth.wake_up_rc "<MAC>;"`。

只读验收（root shell 内）：

```sh
getprop init.svc.bt-wakeuprc
getprop init.svc_debug_pid.bt-wakeuprc
getprop bluetooth.wake_up_rc
uuenv get wake_up_rc
cat /sys/devices/virtual/stpbtfwlog/stpbtfwlog/rclist
```

正常时 `bt-wakeuprc` 是 `stopped`（或本次开机尚未触发），属性里只有真实遥控器，`uuenv` 与 `rclist` 指向同一个地址。若服务是 `running` 且 pid 的命令行是 `nc -p 2323`，说明它已经被 root shell 占住，上面四种副作用都可能发生。

已经写坏的机器用 [`scripts/wakeup-rc-fix.sh`](../scripts/wakeup-rc-fix.sh) 恢复：脚本把真实地址写回 uuenv 并清掉属性里的测试地址；只读检查用 [`scripts/wakeup-rc-check.sh`](../scripts/wakeup-rc-check.sh)。**这只修当前这次开机**；payload 不改，下次开机仍会再劫持一次。当前发布的实验版 APK 仍使用旧 payload，需要按本节重建才能彻底解决。
