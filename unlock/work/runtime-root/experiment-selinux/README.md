# 自定义 SELinux 策略

本目录只保留自定义策略源文件 `dfroot-policy.cil`；编译产物
`dfroot-policy.bin`（942,722 字节，SHA-256
`dc98655eda96da62c4a4093ce36ba522eab07feff80df464b8619a22fce79a68`）未随仓库
保留，需要按下面的步骤在设备上重新编译。

## 策略内容

- 新增受信任域 `dfrootd`、`dfroot_su`，并让 `init` 使用 per-domain permissive；
  普通应用和原厂系统域保持原厂策略，在全局 Enforcing 时继续受限。
- 新增文件类型 `dfrootd_exec`、`dfroot_client_exec` 和套接字类型 `dfroot_socket`，
  包含 `init -> dfrootd`、`dfrootd -> dfroot_su` 的类型转换及 shell 域调用客户端
  连接服务的规则。
- 允许 `init` 执行 `setenforce` 和 `load_policy`。策略只在内存中加载，不写分区。

## 编译方法（设备端）

原厂策略源分布在设备的 `/system/etc/selinux`、`/system_ext`、`/product` 和
`/vendor` 下，mapping 文件为各分区对应的 `mapping/34.0.cil`。设备上的
`/system/bin/secilc` 为 root 所有、0700，策略最大版本为 33。

以 root 读取原厂策略源，与 `dfroot-policy.cil` 放在同一目录后执行（文件名按设备
上的策略源整理；原厂策略源不随本知识库保留）：

```sh
secilc -m -M true -G -N -P -c 33 -f /dev/null -o dfroot-policy.bin \
  plat_sepolicy.cil system-mapping-34.0.cil \
  plat_pub_versioned.cil vendor_sepolicy.cil \
  system_ext_sepolicy.cil system_ext-mapping-34.0.cil \
  product_sepolicy.cil product-mapping-34.0.cil \
  dfroot-policy.cil
```

原记录：`dfroot-policy.cil` 的 SHA-256 为
`94c886917f6bc69b2ddfd6a6a2532ac34d1ba333877789628bfeaee0548ccb96`，按上述命令
编译出的策略为 942,722 字节、SHA-256
`dc98655eda96da62c4a4093ce36ba522eab07feff80df464b8619a22fce79a68`；不加入
`dfroot-policy.cil` 的原厂回退策略为 940,999 字节、SHA-256
`e9cd5ab507a8f5036fbdff0855d60e5aef32a9e77fadfd1f7f66268fda72d773`。

## 用于构建 bootstrap

将编译产物放到 `../experiment-109-lkm/boot/dfroot-policy-v15.bin`，再运行
`../experiment-109-lkm/boot/build-bootstrap.sh`，即可生成嵌入策略的 v15
`bootstrap`、`dfrootd` 与 `su`。
