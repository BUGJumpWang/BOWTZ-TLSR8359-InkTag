# 公开仓库目录和构建依赖

## GitHub 源码范围

保留内容：

- `BOWTZ/tlsr8359/firmware/src/`：当前 TLSR8359 应用源码。
- `BOWTZ/tlsr8359/firmware/static_src/`、`make/`、`makefile`、`project.mk`：启动、链接与构建描述。
- `BOWTZ/porting/`：canonical App V2 适配、Flash 身份记录、渲染和协议源码、测试、资源生成脚本、上游共用协议。许可范围见仓库根 [`THIRD_PARTY_NOTICES.md`](../../THIRD_PARTY_NOTICES.md)。
- `BOWTZ/tools/`、`BUILD_WINDOWS.bat`：构建、依赖引导、资源生成和 BIN 校验。
- `BOWTZ/docs/`、`BOWTZ/ota_uploader/`：维护中的说明和配套 Web Bluetooth Legacy OTA 上传页。
- `BOWTZ/release/v5.3.8/`：发布说明、JSON manifest、校验表、测试记录和真实 C 渲染预览。实际 BIN/ELF/构建日志由 `.gitignore` 排除，应作为 GitHub Release 资产发布。

旧 Nordic 样例工程 `BOWTZ/firmware/`、错误平台说明 `docs/hardware.md`、过期 v5.3.0–v5.3.5 release 文件夹和一次性历史报告已从公开工作树移除；开发期源码备份仍留在 Git 忽略的 `.local/backups/`，不会提交。

## Telink 本地依赖

公开工作树有意不包含 Telink SDK 组件、预编译 `liblt_8258.a`、TC32 工具链和相应运行时。SDK 文件头注明商业/保密许可材料。它们留在维护者本机并由 `.gitignore` 排除。请从有权使用的来源取得与 TLSR8359 工程兼容的 SDK/工具链；**不要提交本地 `components/`、`_ref/`、`tc32_windows/` 或 `tc32_linux/`**。

把 `BOWTZ_TELINK_SDK_ROOT` 指向含 `components/` 与 `tc32_windows/tc32-elf/include/` 的 SDK/Firmware 目录，然后从仓库根运行 `BOWTZ/BUILD_WINDOWS.bat`。bootstrap 会填充忽略的本地依赖路径。无外部 SDK 的干净克隆可以运行可移植 host suite，但会跳过 SDK-bound C 语法检查，也不能生成 TLSR 固件。

## 生成物

- `tlsr8359/firmware/out/` 和根 BIN/ELF/列表被忽略。
- `release/v5.3.8/*.bin`、`*.elf`、构建日志、SHA256SUMS 被忽略；manifest、README、测试结果和 PNG 预览保留。
- `.local/`、Python bytecode、overlay 备份被忽略。

当前目录已初始化为 Git `main` 分支；改动尚未暂存、提交或推送。工作树上有一个已配置的 Git remote，本次未向其执行任何操作。正式提交前请用 `git status --short --ignored` 复查路径，尤其确认 SDK/TC32 项保持 ignored；发布 `.bin` 应通过 GitHub Release 资产单独附加。
