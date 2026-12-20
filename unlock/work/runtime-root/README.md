# 运行时 Root 工作材料（阶段 B）

更新时间：2026-12-17（Asia/Shanghai）

**当前状态：官方 DFRoot/KernelSU 只下载和静态核验，未安装；阶段 B2 attempt 2 已按
用户确认更新安装并启动一次，取得当前开机内的 UID 0（SELinux `u:r:shell:s0`，普通
ADB 仍为 UID 2000/Enforcing）。** root shell 监听者和主机 ADB forward 仍在，清理
尚未获准。原始日志未随知识库保留，结论与哈希见 `docs/validation-results.md`。

## 阶段 B2：109 专用最小变体

[experiment-109/README.md](experiment-109/README.md) 记录了一个不加载内核模块、不安装
SU manager 的 109 专用变体：只 patch 当前设备 `/system/lib64/libbase.so` 的
`ShouldLog` 页缓存（attempt 2），由 init 主线程派生一个只监听设备回环的 UID 0
`u:r:shell:s0` shell。attempt 2 已更新安装并启动一次，成功取得 UID 0；源码和记录
归档在 `experiment-109/attempts/attempt-2/`。attempt 1 的
`LogMessageD1Ev` 目标已安装并启动一次，页缓存写入和清理验证通过但 hook 超时，
没有 Root；旧源码和记录保存在 `experiment-109/attempts/attempt-1/`。当前构建
产物可由 `experiment-109/build.sh` 或 `attempts/attempt-2/build.sh` 重新生成（APK 未随
仓库保留）；不要把它与官方 v4.7 原包混称。

本目录作为知识库只保留文档、源码和构建脚本；编译产物、原始日志与证据、设备提取物
和较大的上游原始元数据已移除以控制体积，需要时按下列记录的哈希与来源重新获取或
构建。

## 已保存

- `downloads/DFRoot_4.7.apk`（未入库）：GitHub 官方 `diabl0w/DFRoot`
  v4.7 release。84,071 字节，SHA-256
  `9e193ffdaada8577e14a04fb19403256b3fa4991fae1331c7956e083c098a7b1`，与 GitHub
  API 的 asset digest 一致；APK v2 签名验证通过（证书主题 CN=KSU Manager）。源 tag
  `v4.7` 精确指向 commit `49e992ef3c9f7ec03c8efea6e3cf552f7ec6a347`。
- `downloads/KernelSU_v3.3.1_32680-release.apk`（未入库）：
  `tiann/KernelSU` 官方 v3.3.1 release，13,637,206 字节，SHA-256
  `b4a059ace71de2fa65cc7f12b1c58d55fc23ab25e057ee4230ce779742abe450`，与 API digest
  一致；APK 签名验证通过；含 `lib/arm64-v8a/libksud.so`。选用 3.3.1 是为对应公开
  27U 120 记录使用的版本，不表示已在本机验证；新 3.3.2 未下载或验证。
- [provenance/artifacts.json](provenance/artifacts.json)：大小、哈希、来源、权限、
  签名证书摘要和审查状态。机器可读，供交接校验。
- [provenance/DFRoot-releases.json](provenance/DFRoot-releases.json)：官方 GitHub API
  发布元数据；KernelSU 的完整发布元数据体积较大未保留，固定哈希见 `artifacts.json`。
- [reference/DFRoot-v4.7](reference/DFRoot-v4.7/)：精确 tag 的只读源码副本；另有
  后续 master 的 fetch 引用，不要在此改代码。
- `official-v4.7-extracted`（已移除）：从 APK 取出的原生 ELF、DEX、manifest 仅供
  离线静态检查，需要时从官方 APK 重新解包，**不可直接在手机上执行**。

## 为什么当前不能直接装官方 APK

1. `work/runtime-root/reference/DFRoot-v4.7/app/src/main/jni/bootstrap.c` 的
   `set_partitions_ro()` 会遍历 `/dev/block/by-name`，对 `super`、`misc`、`steady`
   和所有以 `_a`/`_b` 结尾的块设备打开 O_RDONLY 并调用 `BLKROSET`。该集合包含
   `boot_a/b`、`dtbo_a/b`、`vbmeta_a/b`、`tvconfig_a`、`tvservice_a` 等受保护对象。
   这不是改写其内容，但会改变当前开机内的块设备只读标志，且触及了 AGENTS 禁止
   盲碰的保护设备。**原始 v4.7 APK 不应按当前规则直接安装。**
2. 官方 tag v4.7 与早先阅读的 `master` 不同：v4.7 的 `exp.c` 只尝试 `libc++.so`
   hook；master 在 commit `7a6513a…` 才加入 `libbase.so` 回退。后者没有正式 v4.7
   release 资产，需要自己构建并审查，不能把 master 行为当 release 行为。
3. 原流程要求安装 KernelSU manager 并让 DFRoot 调用它的 `libksud.so`；manager 有
   联网、开机等权限，`libksud` 的 `late-load` 可能生成 `/data/adb` 的持久文件。
   它还带有开机权限，本阶段必须不启用任何自动启动；需要先验证它不会让 Root
   跨重启恢复。若采用简化自定义 bootstrap，也必须另行审查并确认。

## 接下来（需要新决定）

优先在独立 `work/runtime-root/` 副本制作最小、可复现的运行时变体：去掉对任何块设备
的 `BLKROSET`，明确忽略软重启/开机恢复，保留可恢复的页缓存流程；或由用户明确接受
原版 v4.7 的 `BLKROSET` 行为和安装残留。任何构建、APK 安装、ADB 启动或原语触发
均需先更新校验结果，并取得对应确认。
