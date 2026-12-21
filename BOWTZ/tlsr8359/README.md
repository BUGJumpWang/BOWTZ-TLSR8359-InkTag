# BOWTZ TLSR8359 firmware

This directory contains the active BOWTZ 4.2-inch HINK-E042A31-A1 / TLSR8359 target source. Current source release: **v5.3.5**. The legacy v5.2 text below is no longer used; follow the current project guide in [`../README.md`](../README.md).

## Current source/build state

- Recommended full-refresh and experimental B/W partial-refresh firmware: `../release/v5.3.5/` (BIN/ELF are local ignored release assets).
- Production C rounded clock font and Chinese calendar: `firmware/src/reference_ui.c` and `../porting/`.
- Stable BLE public MAC is persisted at Flash address `0x78120`, outside OTA erase range. The GAP address and `IKT_TL_` name suffix derive from the same MAC.
- v5.3.5 includes voltage, estimated battery level and internal MCU temperature UI/BLE telemetry. These readings have not been hardware-calibrated.
- The partial experiment matches the reference old-frame polarity and falls back to a full refresh if BUSY does not assert. The HINK panel has not yet been physically retested.
- Full and partial target variants have been built with the maintainer's local TC32 toolchain; the full host regression suite passes. No v5.3.5 image has been flashed for physical identity or display validation.

## External build dependency

Telink SDK components, library and TC32 toolchain are excluded from the public repository because the local vendor files carry commercial/confidential-license notices. Set `BOWTZ_TELINK_SDK_ROOT` to a compatible, authorized SDK/Firmware directory before running [`../BUILD_WINDOWS.bat`](../BUILD_WINDOWS.bat). See [`../docs/OPEN_SOURCE_LAYOUT_CN.md`](../docs/OPEN_SOURCE_LAYOUT_CN.md).

## Hardware constraints

Use the BOWTZ-specific pin map in `firmware/src/main.h`: BUSY=PC6, RESET=PC5, D/C=PC4, CS=PB4, SCLK=PB1, MOSI=PA1. Do not substitute official HSEL pin profiles or firmware images. The exact panel controller remains unconfirmed.
