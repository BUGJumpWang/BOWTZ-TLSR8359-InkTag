# BOWTZ InkTag TLSR8359 firmware

BOWTZ 4.2-inch, 400×300 black/white/red e-paper tag firmware. Current source release: **v5.3.5**. The design keeps the owner-tested BOWTZ panel pin map and implements the InkTag App V2 BLE adapter, Chinese clock/calendar pages, voltage/temperature telemetry, stable BLE identity, and the Telink Legacy OTA transport.

## Current status

- Recommended full-refresh firmware and experimental partial-refresh firmware are built under `release/v5.3.5/`. Binary/ELF build artifacts are local-only and ignored; publish firmware binaries as GitHub Release assets if desired.
- Rounded clock digits and persistent BLE public MAC/name are in the current source. A host Flash simulation confirms the identity survives cold boot, settings-sector rewrites and erasing the OTA bank. A physical power-cycle check is still required.
- The experimental B/W partial path now uses the reference old-frame polarity, avoids SWRESET during ordinary partial updates and falls back to full B/W/R refresh if no high-active BUSY response appears. The HINK panel has not yet been re-tested with this fix.
- ADC data and the internal temperature sensor are integrated. Voltage is the MCU supply rail; it may not equal battery voltage before a regulator. Neither measurement is hardware-calibrated.

Details: [telemetry and identity](docs/telemetry_v5_3_1.md), [OTA layout](docs/ota.md), [upstream protocol audit](porting/PROTOCOL_AUDIT.md), [public source/SDK layout](docs/OPEN_SOURCE_LAYOUT_CN.md).

## Build prerequisites

The public source repository does **not** include Telink's SDK components, prebuilt library, or TC32 compiler. Telink source headers identify that SDK as confidential/commercial-license material. Obtain a compatible SDK through a source you are authorized to use; the tree should contain `components/` and the matching `tc32_windows/tc32-elf/include/`. Set the environment variable and use the Windows entry point:

```powershell
$env:BOWTZ_TELINK_SDK_ROOT = 'D:\licensed-telink-sdk\Firmware'
.\BOWTZ\BUILD_WINDOWS.bat
```

`tools/bootstrap_tc32.ps1` copies the SDK components/sysroot into Git-ignored local build paths and restores the pinned ATC build support files. With local dependencies already set up, run `python BOWTZ/tools/build_reference_ui.py` to build both variants. The host regression suite is `BOWTZ/porting/tests/run-host-tests.sh`.

## Source and license notes

Generated Chinese glyph bitmaps use Noto Sans SC under OFL 1.1. Lunar/calendar data retains the MIT notice from lunar_python. The included InkTag shared protocol files retain their upstream AGPL-3.0-only license and notice. See the repository-root `THIRD_PARTY_NOTICES.md`. No root license is assigned to BOWTZ-owned code; the maintainer currently leaves those files unlicensed, while all listed third-party notices remain in force.
