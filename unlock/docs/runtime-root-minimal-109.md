# 27U 109 最小运行时变体（attempt 2 成功取得 UID 0）

更新时间：2026-12-17 21:55（Asia/Shanghai）

## 当前状态

**attempt 2 已在当前开机内取得运行时 UID 0。** 通过主机 ADB forward 连接设备回环
root shell，实际返回 `uid=0(root) gid=0(root)`、`context=u:r:shell:s0`、Enforcing、
全能力、`Seccomp: 0`，并与基线同一 `boot_id`。普通 ADB 仍为 UID 2000/Enforcing；
libbase 页缓存已由应用恢复并读回校验。当前停在清理确认前：设备回环 root shell
监听者、主机 ADB forward、`/dev/df` 和已安装的 `df.rootmin` versionCode 2 仍保留，
没有重启、卸载或清除。

attempt 1（`LogMessageD1Ev` 目标）已在 2026-12-17 20:56–20:58 安装并启动一次，
页缓存写入/恢复验证通过但 hook 超时，没有取得 Root；其记录完整保留在
[attempt 1 STATUS](../work/runtime-root/experiment-109/attempts/attempt-1/STATUS.md)。

官方 DFRoot v4.7 原包仍因 `BLKROSET` 触及保护块设备而暂停。下面这条路线不加载
内核模块，也不安装 KernelSU/SU manager；它把上游的页缓存写入原语保留下来，把
执行目标换成当前 109 构建实际导入的 libbase 函数，并由 init 主线程派生一个只监听
设备回环地址的 UID 0 shell。

## 目标选择与 attempt 1/2 依据

| 发现 | 来源 | 影响 |
| --- | --- | --- |
| 官方 APK 内嵌的 `android14-5.15` 模块 `vermagic` 为 `5.15.202-dirty`，本机为 `5.15.148-android14-11-g37010446f523`；本机 `CONFIG_MODULE_FORCE_LOAD` 未设置、`CONFIG_MODVERSIONS=y` | 对官方 APK 的静态提取 + 本机只读内核配置 | 官方模块预计不能在本机 `insmod`；加载模块不能作为本阶段的前置步骤（**静态推断，未实际加载**） |
| attempt 1：本机 `init` 导入 `libbase.so::LogMessageD1Ev`，其 “Untracked pid %d” 路径中有该函数调用 | 本机 init 反汇编；attempt 1 实际运行 | 安装并启动一次后仍未触发，说明仅凭“导入/存在调用路径”不能保证该析构函数在过滤日志时被调用；原因尚未最终确认 |
| attempt 2：本机 `init` 导入 `libbase.so::ShouldLog`，并在 “Untracked pid %d” 路径构造 `LogMessage` 前调用它（init 反汇编 0x171930） | 本机 init 反汇编；attempt 2 实际运行 | 不依赖日志级别或 `LogMessage` 是否真正构造；attempt 2 已实际触发并成功，设备回环 shell 返回 UID 0 |
| 本机 `libbase.so` 的 `ShouldLog` 位于文件偏移 `0x249d0`，首条指令 `0xa9be7bfd`，可执行段尾部代码洞 `0x4c950` 有 1712 字节零空间 | 对本机只读取得的 libbase 做 ELF 分析 | 492 字节 payload（补齐 496）可放入，写入地址 `0x4c9fc`，attempt 2 分支编码 `0x1400a00b` |
| `/proc/1/status` 中 init 为 `Seccomp: 0`、有效能力全开；本机策略允许 `init -> shell` 进程转换，`shell` 对 `shell_exec` 有 entrypoint | 本机只读状态 + 本机 SELinux 策略 | 子进程显式转换到 `u:r:shell:s0` 后执行 `/system/bin/sh`；attempt 2 的结果与该路径相符 |
| 端口 2323 在 attempt 2 前未被本机 `/proc/net/tcp` 监听 | 本机只读检查 | 用作只绑定回环的临时 shell 端口；attempt 2 后仅由 root shell 在 `127.0.0.1:2323` 监听 |

attempt 1 的失败记录在
[attempt 1 STATUS](../work/runtime-root/experiment-109/attempts/attempt-1/STATUS.md)
和启动后原始日志。
失败后普通 ADB 仍为 UID 2000/Enforcing，libbase 读回哈希与基线一致，`/dev/df` 不
存在，2323 没有设备侧 root 监听者。当前没有证据说明漏洞原语不可用；可以确认的是
页缓存写入、读回验证和清理恢复都执行了。

## 变体行为（attempt 2，已执行成功）

1. 更新安装本地测试 APK（包名 `df.rootmin`，versionCode 2，只声明 `INTERNET`，只有
   一个 Activity，没有 receiver/service、开机广播或自启设置）。
2. 用户/ADB 手动启动一次 Activity。应用建立 loopback `IpSecManager` transform，
   由原生进程用 DirtyFrag 的 ESP 页缓存写入原语只修改
   `/system/lib64/libbase.so` 的页缓存。
3. hook 在 init 主线程记录日志时触发（包括其回收孤儿进程的日志路径）：检查
   `uid==0`、`tid==1`，创建 `/dev/df` 一次性标记；子进程把
   `/proc/self/attr/exec` 设为 `u:r:shell:s0`，执行
   `/system/bin/sh -c 'exec /system/bin/toybox nc -s 127.0.0.1 -p 2323 -L /system/bin/sh -l'`。
4. 原生进程检测到 `/dev/df` 后退出；应用把 libbase 的 trampoline 和 shellcode 页恢复
   并读回校验。root shell 是独立进程，仍然存续。
5. 只在主机用 `adb -s 10.1.0.22:5555 forward tcp:2323 tcp:2323` 建立回环转发，然后在
   该通道执行只读验证：`id`、`getenforce`、`/proc/self/attr/current`、`boot_id`、
   uptime 和能力。成功条件是同一 `boot_id` 下由这个实际通道返回 UID/GID 0；看到
   shell 提示符、端口、日志文字或仅 Permissive 都不算成功。

该 shell 的 SELinux 域是 **`u:r:shell:s0`**，不是 `init`，也不是 Permissive。它
是 UID 0 的实际执行上下文，但受 shell 域的 SELinux 限制。若目标要求 init 域或后续
加载模块，这个变体不能满足，应在触发前停止。

## 实际成功的证据

2026-12-17 21:53（Asia/Shanghai）通过主机 `adb forward tcp:2323 tcp:2323` 连接设备
回环 root shell，实际输出（脱敏摘录；原始日志含 `boot_id`）：

```text
uid=0(root) gid=0(root) groups=0(root),3009(readproc) context=u:r:shell:s0
Enforcing
Uid:	0	0	0	0
Gid:	0	0	0	0
CapPrm:	000001ffffffffff
CapEff:	000001ffffffffff
CapBnd:	000001ffffffffff
NoNewPrivs:	0
Seccomp:	0
Seccomp_filters:	0
<boot_id 与基线相同>
   7: 0100007F:0913 00000000:0000 0A ...
  16: 0100007F:0913 0100007F:D353 01 ...
SHELLPID=14502
14307     1 root         toybox                      toybox nc -s 127.0.0.1 -p 2323 -L /system/bin/sh -l
14502 14307 root         sh                          sh -l
```

- `/proc/net/tcp` 的 `0100007F:0913` 表示仅监听设备 IPv4 回环 `127.0.0.1:2323`；
  没有局域网绑定。监听进程是 `toybox nc -s 127.0.0.1 -p 2323 -L /system/bin/sh -l`，
  PID 14307、PPID 1；本次交互 shell PID 14502、PPID 14307。
- 应用日志显示 21:52:38 检测到 `/dev/df`、21:52:40 `cleanup verified`、native
  exit=0；普通 ADB 在 root 验证后仍为 UID 2000/Enforcing，libbase 读回哈希
  `e2ae544f…f284` 与基线一致。原始记录：
  root-shell-raw.txt、
  attempt2-post-root-baseline-raw.txt。
- 本次验证 shell 已发送 `exit` 退出；监听者仍在。没有执行清理、重启或持久化。

## 不变更与不做的事

- 不加载内核模块，不写 `/data/adb`，不安装或启动 KernelSU/SU manager，不调用
  `libksud`/`soft-reboot`，不生成 `/data/adb/modules`。
- 不打开 BootReceiver、通知监听、Start at Boot 或自动恢复；应用没有这些组件。
- 不调用 `BLKROSET`，不打开/写入 `super`、`boot`、`dtbo`、`vbmeta`、`tvconfig`、
  `tvservice` 等保护块设备，不碰 eeprom/factory/persist 等厂商数据。
- 不改变 SELinux 策略或 `enforce`，不写属性，不做 OTA/恢复出厂/清数据。
- 不读 `/proc/utopia_mdb/xc`，不使用 32U 的偏移/样本，不刷写公开第三方 `boot.img`。
- Root shell 只绑定设备 `127.0.0.1:2323`，通过现有 ADB forward 访问；不绑定局域网，
  不启动持久服务，不写开机恢复。

## 产物与证据

- [工作目录说明](../work/runtime-root/experiment-109/README.md)
- attempt 2 测试 APK（未随知识库保留，可由 `attempts/attempt-2/build.sh` 重新构建）：
  24,852 字节，SHA-256
  `c5504deae5a225e4490c7ba98026217c14b778c3349cd0a8d7b0fd7edc184407`；APK v2
  签名通过，测试证书 SHA-256
  `7a48827d155290972204cffe1b6b7d60415f1e2aae20e6fd5bb5d2648f3b04e8`。
- attempt 2 精简原生二进制 SHA-256
  `8c4d6188941d49e5214b5bdfdd18cefc823c4e8852c239e047b9b53af34f3355`；未剥离版本
  `c32f0582ad1dd85106e176023cba23311b131e785d8400fb23fc45f0a72f1f9d`。
- [attempt 1 归档](../work/runtime-root/experiment-109/attempts/attempt-1/STATUS.md)：
  旧 APK、源码和失败说明；旧 APK SHA-256
  `b05a5545eb6699bb8e9cc20c2529819fd1025a83699aee797852b9b0f23c839d`。
- [attempt 2 归档](../work/runtime-root/experiment-109/attempts/attempt-2/STATUS.md)：
  成功说明、APK、源码和原始日志。
- 原始只读基线、
  模块配置/init 状态预检、
  init 导入与日志路径、
  init ShouldLog 路径、
  payload 离线校验。
  原始日志含设备标识，只作受限资料。
- attempt 1 启动后状态/应用日志。
- attempt 2 启动后状态/应用日志、
  root shell 原始验证输出、
  root 后普通 ADB 对照。
- 构建基线：DFRoot v4.7，commit
  `49e992ef3c9f7ec03c8efea6e3cf552f7ec6a347`；本目录新增 payload/Java/构建脚本，
  没有修改 `research/` 或官方参照副本。

## 风险与失败恢复

- 页缓存修改会影响 init 和其它使用 libbase 的进程。若 payload、符号定位或恢复出错，
  可能日志异常、服务异常、ADB 断开、显示/输入异常或重启。应用对写入和恢复都做读回
  校验。
- attempt 1 已证明本机的写入、读回和恢复路径可以执行；它没有触发目标。attempt 2
  改变目标后成功触发了 hook，并返回 UID 0；实际结果仍只在当前开机内有效。
- 如果 hook 超时，应用会恢复 libbase 并退出；不要在失败后自动换偏移或循环重试。若
  ADB 丢失、设备卡住、显示或蓝牙异常，停止发命令，由用户现场观察并单独确认是否
  普通重启。
- 成功后 `/dev/df` 会保留到下次开机；它只是互斥标记，不触发任何自启。测试 APK 会
  留在 `/data/app` 直到按确认卸载。当前 versionCode 2 测试包、设备回环 root 监听者、
  主机 ADB forward 和 `/dev/df` 都仍在。
- 恢复步骤：成功时应用自动恢复 libbase，检查日志中的 `cleanup verified`；若恢复
  校验失败或设备异常，需用户确认普通重启来清除页缓存和 `/dev/df`。不要用恢复出厂、
  Fastboot、刷机或清 `/data/adb` 代替。
- attempt 2 已按用户确认执行并成功；本阶段在取得 UID 0 后停止，没有启用持久化，
  也没有执行清理。下一位执行者若要清理或结束通道，必须重新按 [AGENTS.md](../AGENTS.md)
  取得明确确认，并按[执行手册](runbook.md)阶段 E 处理。
