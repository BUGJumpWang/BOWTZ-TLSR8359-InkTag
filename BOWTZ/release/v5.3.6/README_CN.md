# BOWTZ InkTag v5.3.6

Earlier working release directories were moved under Beta/release, allowing the requested 5.3.6 release numbering without overwriting their contents.

## Firmware

- BOWTZ_InkTag_v5.3.6.bin is the single official firmware build. It uses the previously experimental clock partial-refresh implementation, now promoted without changing its refresh code in this release.
- The image retains the native Telink full-image CRC and is below the 192 KiB dual-bank OTA limit.
- Recovery advertising uses IKT_TL_<device>_OTA to match the standalone WebUI identity convention.

## WebUI Package Status

BOWTZ_InkTag_v5.3.6_webui_ota.zip is a CRC-only WebUI package wrapper around the exact same BIN bytes. The package parser schema and archive integrity are checked locally.

**Do not use this ZIP for an OTA transfer yet.** The BOWTZ firmware still exposes Telink native Legacy OTA, not the standalone WebUI telink-fixed-recovery-v2 Recovery service and status protocol. The Recovery identity change alone does not make the protocols compatible. No BOWTZ hardware/Web Bluetooth transfer has been verified. Use wired flashing for first install and do not assume the ZIP can update the device.

The standalone WebUI source was not changed. Publisher signature verification is not provided by this BOWTZ firmware; only install trusted release artifacts and verify SHA256SUMS.txt.

## Verification

- TC32 official partial-refresh build completed.
- Telink BIN startup header, CRC32 and size limit validated.
- WebUI ZIP structure, manifest schema, unchanged BIN payload and 192 KiB package cap tested.
- Native CLOCK and CALENDAR pages continue their local refresh cadence while BLE is connected or disconnected. After deep-retention wake, the first EPD command restores the display GPIO output state before SPI writes. The WebUI time-sync-then-page-select sequence is recognized as an explicit native page choice during the reconnect guard. A client frame used to display the current native clock/calendar view no longer overwrites that native page mode. Explicit DIRECT_IMAGE and CLEAR pages remain held as static content.
- Following comparison with the user-provided WZBZ v1.1.0 BIN, the C7 clock path now uses a fixed 200 ms settle and WZBZ-style finish sequence. The clock C7 path no longer checks BUSY; a panel that ignores or stalls this waveform will not automatically fall back to full refresh. The display data and LUT are unchanged.
- The local SPI model passes, including short/absent BUSY behavior. The offline retention model reproduces BLE disconnect, timer progression, GPIO direction loss, 29→30, calendar midnight and static-page hold; the formal build restores CS/RESET GPIO before the next EPD command. The HINK physical panel waveform and optical result are not tested.
