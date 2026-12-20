# 上游下载物（不入库）

本目录中的第三方 APK（DFRoot v4.7、KernelSU v3.3.1）体积较大且属于上游发布物，
已通过 `.gitignore` 排除，不随仓库提交，但保留在本地磁盘供校验脚本核对。

来源、资产名称、字节数与 SHA-256 记录在
[`../provenance/artifacts.json`](../provenance/artifacts.json)；如需在 clone 中复现，
可按其中的下载地址与哈希重新获取，并放回本目录。重新获取后
`python3 tools/validate_docs.py` 会核对大小与 SHA-256。
