# BOWTZ 专用蓝牙 OTA 页面

适用：BOWTZ TLSR8359 / HINK-E042A31-A1 / 400×300 黑白红。它使用固件已有的 Telink Legacy 双区 OTA 服务，**直接上传完整 BOWTZ BIN**，不改 InkTag WebUI、不要求 Recovery ZIP，也不把设备伪装成其它品牌。v5.3.6 正式版已具备该 BLE 写入服务，可作为升级到 v5.3.8 的起点。

## GitHub Pages

- 发布现有仓库根目录：在 GitHub 的 **Settings → Pages** 选择发布分支及 **/(root)**，然后访问 `https://<账号>.github.io/<仓库>/BOWTZ/ota_uploader/`。
- 如果用独立的 Pages 仓库，只需要把本目录的 `index.html`、`style.css`、`app.mjs` 和 `protocol.mjs` 放在同一发布目录里。无需 npm、后端或 CDN。BIN 及 `SHA256SUMS.txt` 可照常挂在 GitHub Release。
- 本机预览：在项目根目录运行 `python -m http.server 8765 --bind 127.0.0.1 --directory BOWTZ/ota_uploader`，桌面 Chrome 或 Edge 打开 http://localhost:8765/。不要双击 HTML。Chrome/Edge 的 Web Bluetooth 仍须取得系统蓝牙权限。

## 试刷

1. 断开原 InkTag WebUI（不要同时用两个客户端），保持价签稳定供电。点击「选择蓝牙设备」，核对设备名、MAC 和版本。
2. 选择正式发布的 `BOWTZ_InkTag_v5.3.8.bin`。页面自动检查 Telink 启动头、完整文件长度、CRC32 并计算 SHA-256；SHA-256 只作文件完整性提示，不需要手动输入。确认设备、屏幕和可信固件来源后点击「开始发送」。
3. 发送期间，价签显示等待写入页面；网页的备用区发送进度只表示 BLE 数据已送达，不代表固件已提交。发送完成后检查页面状态，再点击红色「写入固件」。价签复核备用镜像并按 20% 进度桶局刷；通过后显示 `OTA Complete. Resetting.` 并由 Telink OTA 流程重启。保持页面前台、设备在附近，不断电。重连后同一设备报告的运行镜像长度与 CRC32 匹配才显示升级确认。
4. 如果复位后没自动重连，等设备重新广播后点「重连核对」，不会重新写入。若在发送阶段中断，等待 SDK OTA 超时退出（当前上限约 3 分钟）后再连接。结果未知时先核对，**不要立刻重发 END、重刷或断电**。旧固件缺少运行镜像报告，重连只能查看版本，不能确认完整镜像。
5. 首轮建议用备机，留好已验证的 v5.3.6 完整 BIN 和有线恢复方式。试刷成功后，再检查断连时钟继续走字、清屏和直接图片保持静态。

CRC32 和 SHA-256 是完整性/比对手段，不是发布者签名；旧 Telink 服务本身不验证发布者。只使用可信的 BOWTZ 完整 BIN。对不具备兼容 OTA 服务的旧设备，仍需先用有线方式安装兼容固件。

## 测试

项目根目录运行 `node --test BOWTZ/ota_uploader/protocol.test.mjs`。测试覆盖真实 CRC 测试向量、数据包填充和索引、结束帧、断链与取消、镜像读回判定。整套主机回归也会运行 `BOWTZ/porting/tests/test_native_ota_flow.py`，把网页实际生成的 ATT 帧交给固件的收包和 CRC32 验收逻辑，覆盖两个写入区、完整 BIN 上限及内容损坏时禁止 END。测试模拟 Telink SDK 写入，不代替 Chrome/Edge 与实际价签的传输、重启、供电和回连测试。
