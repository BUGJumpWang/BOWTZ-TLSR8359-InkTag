# BOWTZ InkTag v5.3：参考图时钟与中文日历

此文件记录 v5.3 首版和时钟/日历视觉设计；当前源码已演进到 v5.3.5，包含电压/温度、稳定 BLE 身份、现代圆角数字与局刷实验。当前预览和发布信息见 `../release/v5.3.5/` 与 [telemetry/身份说明](telemetry_v5_3_1.md)。本文件的 v5.3 首版二进制/刷新说明是历史记录。

本次修改面向当前工程的 **TLSR8359、400×300 黑白红 BOWTZ 4.2 寸价签**。没有使用旧的 nRF 工程。已完成 Windows TC32 实际编译、链接和 BIN 校验；尚未在实体价签上测试。

## 文件与构建

成品位于 ../release/v5.3/：

| 文件 | 用途 |
| --- | --- |
| BOWTZ_InkTag_v5.3_full.bin | 默认全刷版；新界面与新的断连策略，沿用原有 BWR 全刷命令 |
| BOWTZ_InkTag_v5.3_partial_experimental.bin | 局刷试验版；仅时钟中部黑白数字使用 SSD1683 兼容差分刷新 |
| manifest.json / SHA256SUMS.txt | 文件大小、启动头、CRC32、SHA256 与编译配置 |
| 同名 .elf / _build.log | 调试符号与完整目标构建日志 |
| preview_clock.png / preview_calendar.png | 直接运行固件 C 绘图函数生成的 400×300 预览 |

在项目根目录执行：

~~~text
python BOWTZ/tools/build_reference_ui.py
~~~

脚本使用本工程随带的 TC32 编译器、SDK 静态库和链接脚本；两个变体都强制重新编译，避免旧对象文件混入。默认最后构建全刷版，因此旧路径 BOWTZ/tlsr8359/firmware/BOWTZ_ESL.bin 也是全刷版。可加 --variant full 或 --variant partial 仅构建一个变体；仅构建 partial 时，旧 BIN 路径也会是试验版。此脚本不烧录设备。

## 界面

- 时钟：顶部中文公历、ISO 周数、星期、干支生肖年、农历及下一节气倒计时；中央黑色大七段数字；底部实际 BLE 设备名和 INKTAG 标识。
- 日历：共用顶部和底部；黑红圆角星期条、点状分格、每日农历、节气及常见节日；当天红底白字。支持 4/5/6 行月份，不用固定五行挤压日期。
- 默认周一开头；仍尊重 InkTag SET_TIME 提供的 week_start，App 设为周日时也会相应排列。
- 农历、闰月和节气表覆盖公历 2000—2099 年。日期直接来自设备当前本地软件时间，没有把参考图的 2026-09-20 写死。
- 2026 年包含休假/调休上班标记；其他年份不猜测法定调休安排，周末和传统节日仍正常着色。
- 页脚使用本机 IKT_TL_XXXXXX 实际广播名，不复制参考图中另一台设备的名字。
- 原工程没有提供经过校准并启用的温度/电池采样路径。界面暂显示 --℃、--V 和未知电量图标，不把示例中的 24℃ / 3.0V 当成实测值。

字形子集及日历表已经生成并纳入源码，普通构建无需联网或安装 Pillow/lunar_python。重新生成资源才需要这两个 Python 包；生成器默认读取构建机本地宋体，也支持 --font 指定自己的字体。日历表由 MIT 许可的 lunar_python 1.4.9 生成，许可保留在 porting/LUNAR_PYTHON_LICENSE.txt。

## BLE 断开后到底会怎样

原 v5.2 的连接和断开回调都会无条件设置 m_display_auto_refresh_hold=1，所以 **原版在时钟页断开后，屏幕上的数字会定格；后台 handler_time 仍走时**。

v5.3 的策略如下：

| 断开时所在页面 | 行为 |
| --- | --- |
| CLOCK | 保留时钟页并恢复定时刷新，默认在分钟边界更新 |
| CALENDAR | 保留日历页，仅本地日期变化时自动重绘 |
| CLEAR / GHOST_CLEAN | 保持清屏结果 |
| DIRECT_IMAGE，包括 App 上传的设备信息画面 | 保持当前图片 |

断连不切换显示模式，也不设置强制刷屏标记。静态页的 hold、显示模式和连接保护状态继续保留在 retention RAM；week_start 与 timezone 也已放入 retention RAM。

重连期间仍暂停自动绘图；前 10 秒内首个默认 CLOCK/CALENDAR 请求仍被确认但不切屏。InkTag SET_TIME 仍只校时和保存设置，不直接请求刷屏。明确选择时钟/日历会解除暂停；也可以在断开后让已选中的时钟/日历恢复原有更新周期。

## 局刷试验版的边界

默认全刷版没有启用局刷。试验版参考 GxEPD2 的 GDEY042Z98/SSD1683 黑白差分命令路径：

- 仅更新 x=48、y=88、宽 304、高 144 的中间黑白区域；不把红色日期、农历或页脚放入该窗口。
- 使用 0x26 作为上一帧黑白缓存，并确保窗口外新旧数据一致。普通红色平面的极性没有被全局改变。
- 上一帧时间及有效性放在 retention RAM；重建上一帧数字，不依赖深睡后可能丢失的 15KB framebuffer。
- 首次显示、跨日、换页后回到时钟，以及每 59 次局刷后的下一次更新均走全刷。默认每分钟更新时约每小时全刷一次；用户修改刷新间隔后按更新次数计算。
- 局刷完成后，在不触发新波形的情况下恢复普通 B/W+RED 控制器 RAM，避免后续显式刷新把旧黑白缓存误当成红色图像。
- 全刷也改为已有的非阻塞启动入口，交给 BUSY 状态机收尾，以便主循环继续处理 BLE 和计时。
- 没有上传猜测的 LUT，也没有上报已认证的 InkTag Pro 局刷能力。

**这块 HINK-E042A31-A1 的实际控制器和局刷波形尚无实物确认。** 参考驱动支持局刷，不等于本机面板已验证支持。试验版的实际残影、红色保持、刷新时间、低温表现和功耗都需要上板测量；目前不承诺省电比例。默认全刷版不会获得局刷的功耗收益。

参考资料：

- https://github.com/ZinggJM/GxEPD2/blob/master/src/gdey3c/GxEPD2_420c_GDEY042Z98.cpp
- https://github.com/ZinggJM/GxEPD2/blob/master/examples/GxEPD2x_FastBlackWhiteOnColor/GxEPD2x_FastBlackWhiteOnColor.ino

## 已做验证

- 两个变体分别从源码 TC32 重新编译并链接成功。
- 启动头、224 KiB OTA 尺寸限制、CRC32 校验通过，SHA256 已记录。
- 原有协议、PackBits、图片平面极性、RGB LED、显示完成、OTA 契约和 overlay 回归通过；21 个活动 C 文件通过主机语法检查。
- 使用实际 C 绘图函数检查黑红图层无重叠、数字不越出局刷窗口、六行日历及闰月等案例。
- 4,487 个 2000—2099 年日期与 Python 公历/ISO 周数及 lunar_python 农历交叉核对通过。
- 使用实际 epd.c 和 epd_uc8176.c 的主机 SPI 模拟测试两个变体：旧帧极性、窗口外数据一致、红色保持、59 次局刷后全刷、换页、跨日和颜色缓存恢复通过。
- 编译并运行从实际源文件提取的 BLE 回调，验证时钟/日历恢复、清屏/图片保持、断连不强制刷屏。
- ELF 中 retention 数据结束于 MCU RAM 低 32 KiB 范围之内。

运行新专项测试：

~~~text
python BOWTZ/porting/tests/run_reference_ui_tests.py --calendar-oracle
~~~

## 实机检查与升级

若设备已经运行本工程兼容的 Telink Legacy OTA 服务，可沿用 ota_uploader/index.html 上传对应 BIN；若没有该服务，仍需原有 SWire 有线方式。这里没有更改 OTA 分区或烧录任何硬件。

1. 校时、明确选择时钟，断开 BLE，观察之后两个分钟边界是否更新。
2. 清屏后断开，等待至少两分钟，确认不回时钟；设备信息图片也做同样检查。
3. 检查中文、周末颜色、当日标记，以及 App 周起始日设置。
4. 局刷试验版要检查顶栏和页脚的红色是否稳定、分钟数字有无残影；首次、换页、跨日和定期全刷应仍正常。
5. 若试验版在实物屏上局刷异常，改回本次全刷版。未做实物验证的内容，不按“已认证支持”宣传。

修改前源码与原 BIN 保存在项目根目录 .local/backups/before-reference-ui-v5.3.zip。
