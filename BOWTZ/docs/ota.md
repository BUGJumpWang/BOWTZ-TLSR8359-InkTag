# BOWTZ TLSR8359 BLE OTA (v5.2 baseline)

## Scope

This is the Telink TLSR8359 native **Legacy BLE OTA** server integrated into the stable v5.2 BOWTZ/InkTag build. It is not Nordic nRF52 Secure DFU and it is not the InkTag signed Recovery protocol.

A device without the compatible Telink Legacy OTA service cannot gain OTA merely by opening the browser page; it needs a one-time wired SWire migration. A device already running the compatible OTA-enabled BOWTZ firmware can upload later compatible BIN files directly over BLE using the supplied uploader, without SWire wiring.

## Flash map configured by this port

| Region | Address | Purpose |
|---|---:|---|
| Boot bank A | `0x00000` | Current image at initial migration |
| Boot bank B | `0x40000` | Alternate image |
| Settings sector | `0x78000` | Existing user settings at `0x78100` |
| OTA image cap | 224 KiB total BIN size (including appended CRC32) | `0x38000` bytes, ending at `0x77FFF` |

The 224 KiB cap is intentionally below Telink's SDK maximum for a `0x40000` dual-boot spacing so that the BOWTZ settings sector remains outside the OTA erase/write region. Do not increase this value without re-auditing the complete Flash map, including peer/configuration data.

The configured boot spacing is `0x40000`. The SDK API is configured early, before BLE/system initialization; the BLE stack computes the inactive write bank. Its native OTA engine handles packet sequencing, 16-bit packet CRC, image CRC, boot-bank selection, and reboot. The previous custom updater that copied a new image over address `0x00000` with interrupts disabled is removed from the active build.

## BLE service

- Service UUID: `00010203-0405-0607-0809-0a0b0c0d1912`
- OTA characteristic UUID: `00010203-0405-0607-0809-0a0b0c0d2b12`
- Characteristic supports read, notify, and write without response; CCC is present.
- The characteristic calls Telink SDK `otaWrite` / `otaRead` directly.

## Client

Open `ota_uploader/index.html` using Android Chrome or desktop Chrome/Edge from HTTPS (or localhost). Select the Telink BIN built by this repository, connect to the tag, then start OTA. The page validates the Telink startup header, 224 KiB limit and appended CRC32 before sending.

The uploader uses Telink Legacy OTA framing: `CMD_OTA_START` (`01 FF`), 20-byte data PDUs (2-byte zero-based index, 16-byte data padded with `FF`, CRC16-IBM/Modbus little-endian), and `CMD_OTA_END` (`02 FF` plus maximum index and its one's complement). The uploader listens for a `CMD_OTA_RESULT` notification if the local stack emits one, and also detects a reboot disconnect. Some older Telink Legacy SDK builds report the result only to the server-side callback, so a disconnect alone is not treated as proof of success; reconnect and verify normal advertising/status/display.

The official InkTag App's firmware updater is not assumed to support this BOWTZ board ID. Use the BOWTZ uploader supplied here.

## Build-time gate

`BUILD_WINDOWS.bat` calls `tools/check_telink_ota_bin.py` after the compiler produces `tlsr8359/firmware/BOWTZ_ESL.bin`. It checks:

1. Telink startup magic `0x544C4E4B` at offset `0x08`;
2. `_bin_size_` at offset `0x18` is nonzero and within the OTA cap;
3. BIN total length, including its final 4-byte CRC32, does not exceed 224 KiB;
4. appended big-endian CRC32 (matching this repository’s `tl_firmware_tools.py`) matches the BIN payload.

If validation fails, build returns an error and must not be flashed.

## Safety and limitations

- **No Secure Boot signature/authentication is implemented.** Legacy OTA CRC protects against transmission/storage corruption, not a malicious firmware image. Only use firmware from a trusted build source and only enable this service on devices you control.
- OTA cannot be performed while the tag is running firmware without the compatible native OTA service. Only the initial migration to an OTA-enabled build requires wired SWire flashing; an already migrated tag can receive this update wirelessly.
- If OTA fails, Telink's native dual-bank process is expected to retain the last valid boot bank. This behavior still needs real hardware interruption testing before describing the migration image as production-safe.
- Do not use legacy nRF52832 instructions from earlier versions of this repository for the TLSR8359 board.
- v5.3.5 full and experimental partial binaries were built and validated with the maintainer's local TC32 environment. The TC32 toolchain, Telink SDK and prebuilt `liblt_8258.a` are excluded from the public repository because the local SDK carries commercial/confidential license headers; a clean clone needs an authorized compatible SDK/compiler as documented in `../README.md`.
- The v5.3.5 binaries pass startup-header, size-limit and CRC32 checks, but OTA power-loss recovery and the latest firmware have not been re-tested on physical hardware. For a tag already running the compatible OTA service, upload the resulting full-refresh BIN over BLE. Partial refresh remains experimental and is not related to the BLE OTA path.
