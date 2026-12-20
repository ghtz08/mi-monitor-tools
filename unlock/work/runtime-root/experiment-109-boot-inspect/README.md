# 公开 27U boot 镜像离线检查（未刷写）

时间：2026-12-17 23:43–23:45（Asia/Shanghai）

源文件仍是隔离样本
`research/public-artifacts/UNVERIFIED-DO-NOT-FLASH-boot.img.bin`（大文件不入库，
来源与哈希见 [boot.img.source.json](../../../research/public-artifacts/boot.img.source.json)），
SHA-256 `0b72d127acece9678bfacbbff76883a4a62fb8cae33e676480b1299746b5e639`，78,643,200 字节。
本目录只做离线解包，**没有创建可刷写镜像、没有连接 Fastboot、没有写到设备**。

## 已核实

- 文件是 Android boot image（header v2，page size 2048），内核
  `31,258,632` 字节、gzip 压缩 ramdisk `20,245,624` 字节。
- 解包后的 ramdisk 含 `overlay.d/sbin/{magisk,stub,init-ld}.xz`，`/init` 是
  Magisk 的 `magiskinit` ELF；这是 **Magisk 修补过的 boot 镜像**，不是原厂
  stock boot。
- `.backup/.magisk` 记录：
  ```text
  KEEPVERITY=true
  KEEPFORCEENCRYPT=false
  RECOVERYMODE=false
  VENDORBOOT=false
  PREINITDEVICE=cache
  SHA1=b58beabb942361d8a1504517460baf0714540215
  ```
- `.backup` 里只有 `.magisk`、`.rmlist` 和一个原始 `/init` 符号链接；`.rmlist`
  只列出 Magisk 新增的 `overlay.d` 文件。**没有完整原厂 boot/ramdisk 备份或可验证的
  AVB 原始签名材料可供恢复。**
- 镜像尾部存在 `AVBf` footer，但其存在不等于第三方修补镜像可信或可恢复；目前没有
  与原厂签名/完整 stock 镜像的独立对照，不能据此把它当作验证过的刷写材料。

## 结论

这份第三方镜像只能说明“公开方法的输入确实是 109 的 Magisk 修补 boot”，不能替代
原厂 boot 备份。用它解锁/刷写仍需要：Bootloader 解锁（会清数据）、独立原厂恢复
材料、或在明确接受第三方镜像风险后由用户单独授权。本目录中的 kernel/ramdisk
均是从隔离样本解包出的离线研究材料，**不得刷写、转发或当作原厂镜像使用**。

另外，公开仓库
[Packeting1/MiTV-Beekeeper-Tools](https://github.com/Packeting1/MiTV-Beekeeper-Tools)
确实面向本机 `MiTV-MFFU1` / `OS3.0.109`，其 issue #5 给出了已知的 Fastboot 解锁 +
修补 boot + Magisk v31.0 流程；另一名 109 用户回复成功。该仓库要求已有 root/Magisk，
其 `ADB Keeper` 模块说明“保持 ADB 开启”通常仍依赖 Magisk 开机服务，而不是现有
外壳 root。
