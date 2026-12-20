# 输入源助手开发指南

## 项目结构

本仓库维护 REDMI G Pro 27U 的 Android 应用及同一设备的运行时 Root 研究资料。Kotlin 源码位于 `src/`，界面和服务配置位于 `res/` 与 `AndroidManifest.xml`；研究资料位于 `unlock/`，其接手规则、设备操作确认要求和脱敏要求见 [unlock/AGENTS.md](unlock/AGENTS.md)，其中记录的设备操作不属于应用的默认验证步骤。构建工具和设备授权步骤见 [README.md](README.md)。

- `Main` 管理设置，`Monitor` 负责读取设备状态和执行切换，`PlayerEvents` 接收可选的播放器窗口通知。
- `Parser` 和 `Player` 解析诊断输出，`Search` 决定是否切换，`Cadence` 控制采样间隔。
- 使用四个空格缩进，类名用大驼峰，函数和变量用小驼峰。文档、注释、用户提示和提交说明使用中文。保留系统字段和命令原名。

## Git 提交规范

所有 Git 提交必须遵循 [.commit-convention.md](.commit-convention.md)。

## 修改和测试

保持设备访问与判断逻辑分离。不要将接线状态视为有效视频。无法确认时返回未知，避免切源。总开关默认关闭，普通服务和窗口通知模式应避免重复轮询。

在仓库根目录执行以下命令。

| 命令 | 验证内容 |
| --- | --- |
| `bash build.sh test` | 运行 JVM 离线测试，包括接口顺序、计时、回退、播放器状态及解析 |
| `bash build.sh` | 构建本地测试包并验证签名 |
| `bash build.sh test-dex` | 生成设备计时测试用的 DEX 文件 |
| `bash build.sh bench` | 构建独立性能测试包，配合 `bench/measure.sh` 和 `bench/summary.py` 使用 |
| `bash build.sh trial` | 构建会尝试从 DP 切到 HDMI 1 的实验包，不得作为正式版发布 |

修改逻辑时在 `tests/` 添加回归用例，覆盖状态冲突、短暂丢失、手动干预及无可用接口。回放脚本默认读取 `tests/fixtures/hdmi1.txt`，样本来源和验收步骤见[测试记录](docs/testing.md)。可额外读取 `captures/passive3/samples.jsonl` 和 `captures/passive4/samples.jsonl`，缺少本地快照时仍须通过公开样本检查。新增测试须能在无私人数据的环境中运行。

实机操作前明确指定 `ANDROID_SERIAL`，核对型号与授权范围。安装、授权、重启、待机和主动切源会影响设备，不能作为默认离线验证步骤。实机结果需注明固件、接线、操作与现象。不要提交原始日志、私人采样、厂商文件、密码或密钥。

## 发布

1. 同步更新构建脚本中的版本名、递增的内部版本号、附件名及 README 下载链接。逐个用 `bash -n` 检查脚本，在干净工作副本中完成离线测试。
2. 签名目录默认为 `~/.local/share/mi-monitor-tools`，可用 `MI_SIGNING_DIR` 指定仓库外的其他目录，其中应有单一签名条目的 `release.p12` 和仅含密码一行的 `release.pass`。目录权限设为 700，文件为 600。仅维护者持有正式密钥，需加密备份。配置后所有 APK 共用此签名。正式构建缺少密钥时必须停止。只在可信源码上使用发布密钥。
3. 执行 `bash build.sh release`，用 `apksigner verify --print-certs` 检查签名，核对包名、版本和证书指纹。生成 SHA256SUMS，只上传正式 APK 和校验文件。
4. 标签指向构建所用的提交。发布说明用中文，列明兼容性、权限、升级限制和实际测试范围。下载发布附件并复核校验值。
