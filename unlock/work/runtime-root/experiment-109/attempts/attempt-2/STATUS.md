# Attempt 2: libbase `ShouldLog` hook

时间：2026-12-17 21:14–21:54（Asia/Shanghai）

**结果：成功取得当前开机内的运行时 UID 0。** 普通 ADB 仍为 UID 2000/Enforcing；
root shell 为 UID/GID 0、SELinux `u:r:shell:s0`，只监听设备回环
`127.0.0.1:2323`。没有重启、没有加载内核模块、没有改 SELinux enforcing。

## 实际步骤与结果

- 21:14 更新安装 `DFRootMin-109-test-v2.apk`（SHA-256
  `c5504deae5a225e4490c7ba98026217c14b778c3349cd0a8d7b0fd7edc184407`），包
  `df.rootmin` 从 versionCode 1 更新到 2，只声明 INTERNET，只有一个 Activity。
- 21:52 启动 `df.rootmin/.MainActivity` 一次。应用输出
  `Found: hook=0x249d0 shellcode=0x4c950 len=492 padded=496`，写入并读回验证
  libbase 页缓存，随后 `Triggering hook...`。
- 21:52:38 应用检测到 `/dev/df`；21:52:40 恢复 libbase 并打印
  `cleanup verified`，native exit=0。普通 ADB 读回 libbase SHA-256
  `e2ae544f…f284` 与基线一致。
- 通过主机 `adb forward tcp:2323 tcp:2323` 连接设备回环 root shell，实际输出：
  `uid=0(root) gid=0(root) groups=0(root),3009(readproc) context=u:r:shell:s0`，
  `Enforcing`，`CapPrm/CapEff/CapBnd=000001ffffffffff`，`NoNewPrivs: 0`，
  `Seccomp: 0`，`/proc/net/tcp` 中监听为 `0100007F:0913`（设备回环），
  列表进程为 `toybox nc -s 127.0.0.1 -p 2323 -L /system/bin/sh -l`
  （PID 14307，PPID 1）；本次交互 shell 为 PID 14502、PPID 14307。
- 成功前后同一 `boot_id`；普通 ADB 在 root 验证后仍为 UID 2000、Enforcing。

## 当前残留（未清理，等待用户决定）

- 设备侧 root shell 监听者：`toybox nc -s 127.0.0.1 -p 2323`，PID 14307，PPID 1；
  只绑定设备回环。本次验证 shell 已退出，监听者仍在。
- 主机 `adb -s 10.1.0.22:5555 forward tcp:2323 tcp:2323` 仍在，主机侧只监听
  `127.0.0.1:2323`。
- `/dev/df` 互斥文件存在；应用包 `df.rootmin` versionCode 2 仍安装；应用 Activity
  可能仍在运行。没有执行卸载、删除、杀进程、移除 forward 或重启。
- 该结果是**当前开机内的 u:r:shell:s0 UID 0**，不是 init 域，不是 Permissive，
  也不表示重启后仍然有效。

## 原始证据

- 原始日志未随知识库保留；结论摘要见 `docs/validation-results.md` 与 `experiment-109/README.md`。

原始日志含 `boot_id` 等设备标识，只作受限资料。
