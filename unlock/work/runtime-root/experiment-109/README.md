# 27U 109 最小运行时变体（attempt 2 成功取得 UID 0）

更新时间：2026-12-17 21:55（Asia/Shanghai）

**状态：attempt 2 已更新安装并启动一次，成功取得当前开机内的运行时 UID 0。**
通过主机 ADB forward 访问设备回环 shell，实际返回
`uid=0(root) gid=0(root) context=u:r:shell:s0`、`Enforcing`、有效能力全开、
`Seccomp: 0`，并与基线同一 `boot_id`。普通 ADB 仍为 UID 2000/Enforcing。
libbase 页缓存已恢复并读回校验；root shell 监听者和主机 ADB forward 仍在，**尚未
清理**。

## attempt 1 的事实与改动原因

- 2026-12-17 20:56（Asia/Shanghai）安装 attempt 1（包 `df.rootmin` versionCode 1，
  APK SHA-256 `b05a5545eb6699bb8e9cc20c2529819fd1025a83699aee797852b9b0f23c839d`）。
- 20:57 启动一次。应用成功写入 libbase 的 trampoline 与 shellcode 并读回验证；
  `Triggering hook...` 后等待 10 秒超时，没有 `/dev/df`，没有 root shell。
  随后应用恢复两处页并打印 `cleanup verified`，native exit=2。
- 失败后普通 ADB 仍为 UID 2000/Enforcing，`/system/lib64/libbase.so` 读回 SHA-256
  与基线一致；2323 没有设备侧监听者。
- 失败点在于 init 没有执行 `LogMessageD1Ev` hook。当前假设是 init 的 INFO 日志路径
  被过滤（或该日志语句没有构造 `LogMessage`），因此没有调用析构函数；该假设未确认。
- 因此 attempt 2 把目标改为 init 在日志构造前调用的
  `_ZN7android4base9ShouldLogENS0_11LogSeverityEPKc`。payload、root shell 目标和所有
  边界不变。attempt 1 的源码/APK/原始日志保存于 `attempts/attempt-1/`。

## attempt 2 的结果

- 2026-12-17 21:14 更新安装 v2 APK（包 `df.rootmin` versionCode 2，APK SHA-256
  `c5504deae5a225e4490c7ba98026217c14b778c3349cd0a8d7b0fd7edc184407`）。
- 21:52 启动一次。应用写入 libbase 的 `ShouldLog` hook 并读回验证，21:52:38 检测到
  `/dev/df`，21:52:40 打印 `cleanup verified`，native exit=0。
- 通过主机 `adb forward tcp:2323 tcp:2323` 连接设备回环 root shell，实际读回
  `uid=0(root) gid=0(root)`、`context=u:r:shell:s0`、`Enforcing`、全能力、
  `Seccomp: 0`；`/proc/net/tcp` 显示监听仅绑定 `127.0.0.1:2323`。
- 监听进程为 `toybox nc -s 127.0.0.1 -p 2323 -L /system/bin/sh -l`（PID 14307，
  PPID 1）；本次验证 shell 为 PID 14502。成功前后普通 ADB 仍为 UID 2000/Enforcing，
  libbase 读回哈希与基线一致，`boot_id` 未变。
- 详细归档：[attempt 2 STATUS](attempts/attempt-2/STATUS.md)。当前残留：设备回环
  root 监听者、主机 ADB forward、`/dev/df`、已安装的 `df.rootmin` versionCode 2；
  清理需另行确认。

## 为什么不再把官方 DFRoot 原包作为第一步

- 官方 v4.7 的 `bootstrap.c` 会对包含保护分区的块设备调用 `BLKROSET`，不符合当前
  规则，原包仍未安装。
- 官方 APK 内嵌的 `android14-5.15` 内核模块（从官方 `libdfroot.so` 的只读副本中
  提取，SHA-256 `8b4d0a88ac07302415fb5483c2017412e7b67106a3b46b45aa9868d86fb5a3a5`）
  的 `vermagic` 是 `5.15.202-dirty`；本机运行内核是
  `5.15.148-android14-11-g37010446f523`。本机 `CONFIG_MODULE_FORCE_LOAD` 未设置，
  `CONFIG_MODVERSIONS=y`，因此这个模块预计无法通过 `insmod` 的版本校验。这个结论
  是静态推断，未在设备上实际加载模块。
- 公开 32U 记录也提到其最终抽查未见到对应模块加载。本机没有把“加载模块成功”当作
  前置事实。

## attempt 2 的做法

1. 应用取得 Android `IpSecManager` 的 loopback UDP 封装套接字、SPI 和 AES-CBC
   transform，使用与上游 DFRoot 相同的 DirtyFrag 页缓存写入原语。
2. 只写 `/system/lib64/libbase.so` 的页缓存，不改磁盘上的 system 分区，也不碰块设备。
   目标是 `_ZN7android4base9ShouldLogENS0_11LogSeverityEPKc`。
3. 在等待 10 秒的窗口内，init 主线程记录日志（包括回收孤儿进程的日志）时执行 payload。
   payload 先检查 `getuid()==0` 和 `gettid()==1`，用 `/dev/df` 作为一次性互斥标记。
4. payload 在子进程中把 `/proc/self/attr/exec` 设为 `u:r:shell:s0`，然后执行：

   ```text
   /system/bin/sh -c 'exec /system/bin/toybox nc -s 127.0.0.1 -p 2323 -L /system/bin/sh -l'
   ```

   得到的是 **UID 0、SELinux 域为 `u:r:shell:s0` 的 shell**，只监听设备回环地址。
   这不是 init 域，也不是 SELinux Permissive。若持有者只接受 init 域或需要后续加载
   模块，这个变体不满足。
5. 上级进程轮询到 `/dev/df` 后退出，应用恢复 libbase 的原始 trampoline 和 shellcode
   页内容并再次读回校验。root shell 是该次 hook 派生出的独立进程，不依赖 libbase
   继续处于 patch 状态。

不使用内核模块、KernelSU/SU manager、`libksud`、bootstrap、`/data/adb`、`/vendor`
脚本或 `bt-wakeuprc`。应用没有 BootReceiver、前台服务、通知监听或开机权限。

## 本机离线证据

只读复检与原始输出未随知识库保留；结论摘要见 `docs/validation-results.md`。

- 复检时构建仍为 `OS3.0.109.0.UFFMAMN`、`locked`/`green`、`Enforcing`，普通 ADB 仍为
  UID 2000、有效能力为零；attempt 1 前后 `boot_id` 未变，uptime 连续增加。
- 当前 `/system/lib64/libbase.so` 的 SHA-256 为
  `e2ae544fd269592393a3f5568dda29a300ab6e20a55d57ad9b8f60b1f096f284`。
  attempt 2 的目标符号位于文件偏移 `0x249d0`，首条指令为 `0xa9be7bfd`；可执行段的
  尾部代码洞在 `0x4c950`，有 1712 字节零空间。payload 为 492 字节（补齐后 496 字节），
  入口偏移 `0xac`，写入地址 `0x4c9fc`，hook 分支编码为 `0x1400a00b`。
- 从本机只读取得的 `/system/bin/init`（SHA-256
  `847cf7f7b02baaebd71ca710c81d9bf75ac350811a717aa03a5133e937b0c915`）导入
  `libbase.so::ShouldLog`；其 “Untracked pid %d” 路径在日志构造前调用
  `ShouldLog@plt`（init 反汇编 0x171930）。这与 `LogMessageD1Ev` 不同，不依赖
  `ShouldLog` 返回真、也不依赖 `LogMessage` 是否真正构造。attempt 2 已实际触发成功，
  设备回环 shell 返回 UID 0；静态路径与运行时结果一致。
- `/proc/1/status` 可读部分显示 init 的 `Seccomp: 0`、`CapEff: 000001ffffffffff`。
  本机 SELinux 策略中 `init -> shell` 的 `process transition` 允许，
  `shell` 是 `netdomain` 成员并对 `shell_exec` 有 `entrypoint`/`execute` 权限。
  这些是策略静态分析；attempt 2 的运行时结果与该路径相符，root 证据见上。
- attempt 2 前 `/proc/net/tcp` 中没有端口 2323 的监听者；attempt 2 后由 payload 创建
  了仅绑定 `127.0.0.1:2323` 的 root shell 监听者。

attempt 2 运行后的实际结论与哈希见 `docs/validation-results.md`；原始日志未随知识库保留。

## 产物

当前 attempt 2 产物在 `build/`，attempt 1 产物在 `attempts/attempt-1/`：

| 文件 | 字节数 | SHA-256 |
| --- | --- | --- |
| `build/DFRootMin-109-test-v2.apk` | 24,852 | `c5504deae5a225e4490c7ba98026217c14b778c3349cd0a8d7b0fd7edc184407` |
| `build/libdfroot.stripped.so` | 21,016 | `8c4d6188941d49e5214b5bdfdd18cefc823c4e8852c239e047b9b53af34f3355` |
| `build/libdfroot.unstripped.so` | 29,896 | `c32f0582ad1dd85106e176023cba23311b131e785d8400fb23fc45f0a72f1f9d` |
| `build/test.keystore` | 2,590 | `73d771384a213ad54d89fefeea2276da1016f0917ec121c6d2d2b1b7dca8e81e` |

- APK 包名 `df.rootmin`，versionCode 2，versionName `0.2-test`，minSdk 28，targetSdk 34。
- 只声明 `android.permission.INTERNET`；只有一个 MAIN/LAUNCHER Activity，没有
  receiver/service/provider，没有开机广播权限；`extractNativeLibs=true`。
- APK v2 签名通过，证书 DN `CN=DFRootMin Test`，证书 SHA-256
  `7a48827d155290972204cffe1b6b7d60415f1e2aae20e6fd5bb5d2648f3b04e8`。
  这是本地测试密钥，不是上游或平台签名。
- 原生二进制只依赖 `liblog.so`、`libdl.so`、`libc.so`；静态字符串中没有
  `/dev/block`、`BLKROSET`、`/data/adb`、`insmod`、`ksud`、`/vendor` 脚本或蓝牙服务。

## 构建来源

- 基线：`diabl0w/DFRoot` tag `v4.7`，commit
  `49e992ef3c9f7ec03c8efea6e3cf552f7ec6a347`，许可证见本目录 `LICENSE`。
- 复用其页缓存写入、ELF 符号定位和分支编码逻辑；`jni/payload.S`、简化后的 `jni/exp.c`
  以及 `java/df/rootmin/MainActivity.java` 为本目录新增/改写。没有修改 `research/`
  或官方源码参照副本。
- 构建脚本：`build.sh`。工具链：NDK 30.0.16248370、build-tools 36.0.0、
  compileSdk 37 的 `android.jar`、OpenJDK 25。
- 重新构建：

  ```sh
  work/runtime-root/experiment-109/build.sh
  ```

  脚本会在本机重新生成 `build/` 产物；签名密钥若已存在会复用，因此相同输入可重复
  得到相同 APK（除非环境或密钥变化）。

## 风险、失败恢复与确认

- 修改 libbase 页缓存可能影响 init 或其它链接 libbase 的进程；如果 payload 或分支
  出错，可能表现为日志异常、ADB 断开、服务/显示异常或重启。attempt 1/2 已证明本机
  写入和恢复路径可用，但每次新目标仍需读取校验。
- 成功时应用会恢复 libbase；如果恢复校验失败，停止操作，不继续试探。必要时只能由
  用户确认普通重启来清除页缓存和 `/dev/df`。本变体不发重启命令、不改 Bootloader、
  不碰块设备或保护分区。
- root shell 只绑定 `127.0.0.1:2323`，通过现有 ADB forward 访问，不绑定局域网。
  它是明文 root shell，验证完成应尽快结束会话；本阶段成功即停，不启用持久化。
- attempt 2 的包 `df.rootmin` versionCode 2、设备回环 root 监听者、主机
  `adb forward` 和 `/dev/df` 仍在；没有进行卸载、杀进程、移除 forward、删除或重启
  操作，因为清理需要再次确认。
- attempt 2 已按用户确认执行并成功；本阶段在取得 UID 0 后停止，没有启用
  BootReceiver、通知监听、自动恢复或任何持久化。
