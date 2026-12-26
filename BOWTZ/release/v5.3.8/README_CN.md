# BOWTZ InkTag v5.3.8

目标：TLSR8359 / HINK-E042A31-A1 / 400 x 300 BWR。此版修复 OTA 两阶段提交的延迟 END 包保存，并新增可自定义 BLE 名称后六位 ID。

- 完整固件：`BOWTZ_InkTag_v5.3.8.bin`，106,868 字节，SHA-256 `ce9ea8dd271da4e18d2e2566ccbc3d36889ceaf1e175afdd383e5e8d3cd71b83`，BIN 尾部 CRC32 `ACB15821`。
- 仍使用完整应用 BIN，不生成 OTA 专用镜像或 ZIP。最大接收容量 192 KiB，两个启动区分别按原生 Telink OTA 机制处理。
- OTA 页面：`BOWTZ/ota_uploader/`。先「开始发送」完整 BIN 到备用区，再由红色「写入固件」按钮提交；价签在发送阶段保持等待页，提交复核时按 20% 进度桶局刷，成功显示 `OTA Complete. Resetting.` 后重启。
- 固件只在全部数据收到且备用区完整 BIN CRC32 验证通过后，才将 END 交给 Telink SDK。重连后，页面核对同一设备的运行镜像大小和 CRC32。
- 保留已确认有效的断连时钟修复；OTA 屏幕改为黑白。InkTag WebUI 未修改。

完整主机回归、网页协议测试、两启动区的完整 BIN 上限互操作和损坏镜像拦截测试通过。尚未在 Chrome/Edge、GitHub Pages 和 HINK 实机上验证 OTA 传输、掉电行为或重启重连；建议备机试刷，并保留 v5.3.6 BIN 和有线恢复方式。CRC32 与 SHA-256 是完整性比对，不是发布者签名。
