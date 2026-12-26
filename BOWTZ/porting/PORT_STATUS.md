# BOWTZ InkTag App V2 · v5.3.9

Target: BOWTZ ED0420, TLSR8359F512ET32, HINK-E042A31-A1, 400×300 BWR. [Release notes](../release/v5.3.9/README_CN.md) · [Installation](../ota_uploader/README.md) · [OTA protocol](../docs/ota.md).

## Supported functions

- InkTag App V2 handshake, device information, status, time, fixed screen profile, clock, calendar, clear and direct BWR image transfer. Direct transfer supports PackBits, CRC32 and completion events.
- The clock uses the C7 waveform with a 200 ms settling interval and a daily full refresh. Clock and calendar keep updating offline; direct images and clear remain static. SPI output direction is restored after deep retention before sending display commands.
- MCU supply voltage, estimated battery level and internal chip temperature are available through BLE. The RGB activity indicator drives all three channels together. The board wiring is PD2 blue, PD3 red and PD4 green.
- The public MAC at 0x78120 is independent of the configurable six-character Bluetooth ID. Recovery uses the _OTA suffix. The normal firmware supports direct OTA without a mode change.
- The BOWTZ uploader supports grouped transfer with receiver feedback, explicit commit, staged-image CRC32 verification, boot-bank switching via the Telink SDK and reconnect verification. The same complete BIN is used for TX-SWS wired flashing. No ZIP is required.

## Limits and validation

This build does not provide publisher signature verification, the standalone InkTag fixed-Recovery service, NFC, Find, Pro activation, stored image slideshows or user-defined screen layouts. CRCs and SHA-256 are integrity checks, not publisher authentication.

The HINK device was used to confirm offline clock updates, BLE OTA and custom names on the equivalent pre-release firmware. Host checks cover rendering, storage, transport and error handling; they do not certify power interruption safety, optical performance or ADC calibration. See [validation results](../release/v5.3.9/TEST_RESULTS_CN.txt).

The public repository excludes Telink SDK components and TC32. See [build prerequisites](../docs/OPEN_SOURCE_LAYOUT_CN.md).
