# 109 init 域 shell 离线候选（未安装、未触发）

时间：2026-12-17 23:38–23:40（Asia/Shanghai）

## 目的

这是“提高当前 root 权限”的第一份离线候选：尝试让 `ShouldLog` hook 在 init
上下文里创建一个 init 域的交互 shell，并由一个 shell 域的 TCP relay 转发到设备回环
端口。它与已安装的 attempt 2 相比：

- 包名仍为 `df.rootmin`，versionCode **3**、versionName `0.3-init`；
- 使用新互斥/成功标记 `/dev/df2`，避免与当前 `/dev/df` 冲突；
- 新 relay 端口 `2324`，不影响当前 `127.0.0.1:2323` 的 shell 域 root shell；
- 不加载内核模块、不刷分区、不修改文件系统。

## 构建结果（仅离线）

- 构建：`bash build.sh`
- APK：`build/DFRootMin-109-init-v3.apk`，24,852 字节，
  SHA-256 `ae3c21670291a0f7f8f642ef9c4b4c94a7aeabfa423e19cce9f05472fe028df4`
- 精简原生库 SHA-256 `d105db5a443d3c0708bdab7d7a533924692ad518d655a9525fa6db5015fc2d9f`
- payload：`payload_data` → `payload_end` = 864 字节；`ShouldLog` 尾部代码洞为
  1712 字节，长度可容纳。`payload_start` 在 `0xe0`，原首指令副本在 `0x358`。
- 签名证书 SHA-256 仍为
  `7a48827d155290972204cffe1b6b7d60415f1e2aae20e6fd5bb5d2648f3b04e8`。

## 静态策略复核：当前不可行

离线构建后重新核对本机 policy，发现该路线在 **SELinux Enforcing** 下存在硬阻断，
因此**未安装、未触发**：

1. 当前 shell 域关闭 enforcing 已实测失败：写 `/sys/fs/selinux/enforce` 触发
   `avc: denied { setenforce }`（D19）。离线 policy 中也没有任何域获得
   `security:setenforce` allow，只有 neverallow/dontaudit。
2. 不能通过“去掉 `setexeccon`，让 init 直接 exec `/system/bin/sh`”获得 init 域
   shell：policy 明确有
   `neverallow init file_type (file (execute_no_trans))` 和
   `neverallow init fs_type (file (execute_no_trans))`。init 对 `shell_exec` 有
   `execute`，但没有 `execute_no_trans`，也没有
   `typetransition init shell_exec process shell`；无转换的 exec 会被拒绝。
3. `init` 能 exec 到其他域，但不能以 init 域继续 exec 任意程序。即使 hook 在 init
   上下文运行，也只能在那段代码执行期间做 init 域动作，不能简单地派生一个
   “init 域 `/system/bin/sh`”长期运行。
4. 本候选原先还尝试用 `socketpair` 跨域传递 relay 的 fd；在上述 exec 阻断之外，
   shell 域对 init 创建的另一端是否允许 socket 读写也未被证明，因此不能作为可
   验收方案。

相关原始输出未随知识库保留；摘要见 `docs/validation-results.md`。本目录产物只是
一份**不合格的离线研究构建**；不要安装或触发，不要用它的成功标记作为权限证据。

## 结论与下一步

当前策略下，靠现有 `ShouldLog` 用户态 hook 能取得的最高**交互式** root 是已有的
`u:r:shell:s0` UID 0 shell；它可以做 init 域的**脚本化动作**（hook 尚未返回时），
但不能派生出 init 域交互 shell，也不能通过 `setenforce` 获得 Permissive。

要再提高交互式 root，需要另开更高风险的路径：例如加载能修改内核 SELinux 状态的
兼容内核模块，或解锁 Bootloader 后刷入 Magisk/KernelSU 类启动镜像。两者都不在本
阶段授权范围内，且目前没有可用的匹配模块/原厂启动镜像；需要用户明确选择新的范围。
