# Attempt 1: libbase `LogMessageD1Ev` hook

时间：2026-12-17 20:56–20:58（Asia/Shanghai）

**结果：未取得 Root，hook 超时；页缓存写入和应用内恢复均已验证，设备保持
UID 2000/Enforcing。**

- 安装的 APK：本目录 `DFRootMin-109-test.apk`，SHA-256
  `b05a5545eb6699bb8e9cc20c2529819fd1025a83699aee797852b9b0f23c839d`。
  安装成功，包 `df.rootmin` versionCode 1，`pm path` 返回 base.apk。
- 记录到的应用日志：`Found: hook=0x24c90 shellcode=0x4c950 len=492 padded=496`；
  写入 496 字节 shellcode 和 16 字节 trampoline，应用读回验证通过；
  `Triggering hook...` 后 10 秒 `timeout: init did not execute the hook`；
  应用恢复两处页并打印 `cleanup verified`，native exit=2。
- 应用超时后普通 ADB 仍为 `uid=2000(shell)`、`Enforcing`，`/dev/df` 不存在；
  `/system/lib64/libbase.so` 重新读取的 SHA-256
  `e2ae544fd269592393a3f5568dda29a300ab6e20a55d57ad9b8f60b1f096f284` 与基线一致。
- 未创建 root shell，2323 端口没有出现 root 监听者。
- 失败点定位：应用确实把 libbase 页缓存改成了目标内容并恢复了；但没有观察到 init
  执行 payload。当前假设是 init 的 INFO 日志路径被过滤（或该日志语句未构造
  `LogMessage`），导致 `LogMessageD1Ev` 未被调用；**该假设尚未运行时确认**。
  因此下一候选改为 hook `libbase.so::ShouldLog`，它在该日志构造之前调用，不依赖
  `LogMessage` 是否真正记录。

原始证据：

- 原始日志未随知识库保留；结论摘要见 `docs/validation-results.md` 与 `experiment-109/README.md`。
