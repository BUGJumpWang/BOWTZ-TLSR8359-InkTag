# BOWTZ InkTag TLSR8359 firmware

BOWTZ 4.2-inch, 400×300 black/white/red e-paper tag firmware. Current source release: **v5.3.7**. The design keeps the owner-tested BOWTZ panel pin map and implements the InkTag App V2 BLE adapter, Chinese clock/calendar pages, voltage/temperature telemetry, stable BLE identity, fixed Recovery handoff and Telink native dual-bank OTA.

## Current status

- [BOWTZ OTA updater and Pages deployment guide](ota_uploader/README.md): select the official complete BIN and check its published SHA-256. The same BIN fits the native 192 KiB Telink OTA limit; no separate OTA image or ZIP is generated. Existing InkTag WebUI remains unchanged. v5.3.7 verifies the staged image before committing and reports the installed image size and CRC32 for read-back.
- The C7 clock face and layout are unchanged from the hardware-confirmed v5.3.6.
- Clock refresh uses the existing B/W C7 LUT and a 200 ms settle. Calendar, device information and OTA retain their separate three-colour paths.
- The BLE public MAC is persisted outside the OTA erase range; a host Flash simulation confirms it survives cold boot, settings-sector rewrites and clearing the OTA bank. A physical power-cycle check is still required.
- CLOCK and CALENDAR run on local time across BLE link changes; disconnect does not force a duplicate draw. A completed direct upload or CLEAR holds the static page. After a deep-retention wake, the first EPD command restores the SPI pins if CS output was disabled, without resetting the panel. Host tests model GPIO loss, not optical results on HINK hardware.
- ADC telemetry is integrated. Voltage measures the MCU supply rail, which may differ from battery voltage before a regulator. Neither measurement has been hardware-calibrated.

Details: [telemetry, identity and partial-refresh investigation](docs/telemetry_v5_3_1.md), [OTA layout](docs/ota.md), [upstream protocol audit](porting/PROTOCOL_AUDIT.md), [open-source layout](docs/OPEN_SOURCE_LAYOUT_CN.md).

## Build prerequisites

The public source repository does **not** include Telink SDK components, the prebuilt library or the TC32 compiler. Telink SDK files carry commercial/confidential-license headers. Obtain compatible SDK files through a source you are authorized to use. Set `BOWTZ_TELINK_SDK_ROOT` to a directory containing `components/` and the matching `tc32_windows/tc32-elf/include/` tree, then run:

```powershell
$env:BOWTZ_TELINK_SDK_ROOT = 'D:\licensed-telink-sdk\Firmware'
.\BOWTZ\BUILD_WINDOWS.bat
```

The bootstrap copies local dependencies into Git-ignored paths. With those dependencies already present, `python BOWTZ/tools/build_reference_ui.py --variant official` builds the one official BIN used for wired flashing and native OTA. Run host regression tests with `bash BOWTZ/porting/tests/run-host-tests.sh`; SDK-bound checks skip cleanly if the SDK is absent.

## License scope

There is no root license covering all files. The maintainer leaves BOWTZ-owned code without a license grant. The included InkTag shared protocol files keep upstream AGPL-3.0-only notices; Noto Sans SC and lunar/calendar data retain their respective notices in the root `THIRD_PARTY_NOTICES.md`.
