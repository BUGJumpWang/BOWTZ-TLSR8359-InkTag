# BOWTZ InkTag TLSR8359 固件源码

本项目是 BOWTZ 4.2 寸、400×300 黑白红电子价签的 TLSR8359 固件工程，当前源码版 **v5.3.7**。

- 项目功能与构建依赖：[BOWTZ/README.md](BOWTZ/README.md)
- 当前发布说明：[v5.3.7](BOWTZ/release/v5.3.7/README_CN.md)
- [BOWTZ 独立 OTA 页部署与操作说明](BOWTZ/ota_uploader/README.md)：直接上传完整 BIN，不用 ZIP。
- 遥测、BLE 身份和局刷调查：[BOWTZ/docs/telemetry_v5_3_1.md](BOWTZ/docs/telemetry_v5_3_1.md)
- 开源目录及外部 SDK 说明：[BOWTZ/docs/OPEN_SOURCE_LAYOUT_CN.md](BOWTZ/docs/OPEN_SOURCE_LAYOUT_CN.md)
- 第三方许可通知：[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)

源码包含 InkTag App V2、时钟、日历、持久 BLE 身份及遥测。v5.3.7 保留 v5.3.6 已实测通过的断连走时和局刷，增加原生 OTA 提交前的备用区校验及重启后的镜像读回。

Telink SDK 与 TC32 工具链不随 GitHub 源码发布；SDK 文件头带有保密/商业许可说明。需要从有权来源取得匹配工具链后才能目标编译。BOWTZ 自有代码目前不授予一个统一许可证；上游共用代码和字体/日历资产保留各自许可。
