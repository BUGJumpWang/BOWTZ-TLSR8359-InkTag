# BOWTZ -> InkTag App V2 port status (v5.3.6)

v5.3.7 fixes clipped Latin strokes in bottom-bar fixed cells. v5.3.8 uses one host-SPI-tested software UI with matching active-low previous/current frame encoding for same-page 400x300 BWR partial updates; the clock/calendar window includes upper-right telemetry, and the OTA window includes its full progress bar plus the right-side telemetry. The InkTag firmware-update page keeps temperature/battery in the header and places the InkTag wordmark on the red plane.

Target: BOWTZ 4.2-inch HINK-E042A31-A1, 400x300 BWR, TLSR8359F512ET32. Preserve the owner-tested BOWTZ pin and display baseline. The public InkTag TLSR HSEL release does not include its application source; this port combines the published shared App V2 protocol files with BOWTZ/Telink adapter, display and Flash bindings.

## Implemented

- InkTag App V2 GATT identity/handshake, status, time/profile, clock/calendar/clear/direct-image modes, direct BWR transfer, CRC32, PackBits and correlated completion events.
- ADC telemetry: MCU supply rail voltage, estimated battery percentage, and internal MCU temperature; values are exposed in the UI, GET_STATUS and standard GATT characteristics. These measurements are not yet hardware-calibrated.
- Stable public BLE address at Flash `0x78120`, outside the OTA cold-boot erase range. The advertised public address and `IKT_TL_` suffix derive from the same CRC-checked record; settings-sector rewrites preserve it.
- Rounded capsule time font. CLOCK/CALENDAR resume their refresh behavior after disconnect; CLEAR and uploaded static images stay held.
- RGB map is board-tested: PD2 blue, PD3 red, PD4 green. The activity indicator pulses all channels together.
- The previously experimental 0xDC B/W partial operation is the sole official v5.3.6 display build. Its implementation is frozen for this release; absent BUSY activation falls back to full refresh. Physical HINK validation remains outstanding.
- Native Telink dual-bank OTA stays the only firmware writer. Its ATT callback observes accepted packets and reads `_bin_size_` from the Telink header; the on-device update view advances in 5% buckets. Recovery uses the same complete-BIN writer and includes the appended CRC32 in its declared total. Initial/failure display updates use full refresh; intermediate progress may use differential refresh.

Implemented: InkTag V2 Recovery entry from normal firmware, persisted Recovery role outside both OTA banks, `_OTA` advertising identity and on-device Recovery page. The official v5.3.6 build keeps the Telink native dual-bank Legacy OTA writer. A CRC-only WebUI ZIP wrapper is generated without changing BIN bytes, but the standalone WebUI fixed-Recovery GATT/status protocol is not implemented; the ZIP is not ready for device transfer. CRC is not publisher authentication.

Still not implemented: stored image resources/slideshow, NFC, Find, activation/password, custom settings/layout, publisher-signed Recovery verification and hardware-qualified panel partial refresh.

## Partial refresh investigation

The official v5.3.6 B/W differential frame and LUT data are unchanged. Following comparison with WZBZ v1.1.0, C7 now uses a fixed 200 ms settling interval and WZBZ-style 0x22 0x83 finish / 0x02 power-off sequence. The clock C7 path no longer gates completion or fallback on BUSY. This removes the prior protection against a panel that ignores or stalls C7, so physical HINK testing is required before relying on it. Host SPI tests cover short and absent BUSY observations.

## Fixed Recovery and complete-image OTA

The v5.3.6 normal application advertises the Recovery capability. An accepted SYSTEM_ACTION/OTA_RECOVERY persists a CRC-checked role marker at Flash 0x78150, displays the Recovery waiting page, acknowledges and schedules reboot. BLE advertising and the Generic Access device-name value use the normal IKT_TL_ identity plus _OTA. Native Telink OTA still accepts a complete BIN through its Legacy OTA characteristic. The additional ZIP only wraps that BIN for WebUI package parsing. The standalone WebUI instead requires a separate telink-fixed-recovery-v2 service/status protocol, which this firmware does not yet expose.

The standalone WebUI distribution is present under webui-standalone, but its application source is not. `_OTA` matches its Recovery-name convention. Browser handoff and fixed-Recovery OTA remain unverified and incompatible with the current native Legacy writer. Recovery CRC is not publisher authentication.

## Build and host validation

- v5.3.8 full and experimental partial variants were built and linked using the maintainer's local Windows TC32 environment. Startup header, OTA size and CRC32 checks passed.
- v5.3.6 single official partial-refresh firmware was built and linked with TC32. It is under the 192 KiB Telink OTA ceiling and passed startup-header and CRC32 checks. The BIN SHA-256 and CRC are recorded in the release manifest.
- WebUI ZIP packaging tests pass for schema, unchanged BIN bytes, stored ZIP entries and the 192 KiB cap. This does not validate the Recovery GATT transfer protocol.
- Host regression results are being rerun after the release-layout changes; a prior invocation failed without diagnostic output in the current compiler environment.
- BLE identity Flash tests cover first write, cold boot, OTA-bank erase, settings-sector rewrite, corrupted-record recovery and MAC validation.
- Host tests do not establish BLE address persistence on a physical tag, ADC calibration, panel-specific partial waveform behavior, or OTA interruption safety. Recovery re-advertisement, WebUI selection and OTA still need HINK device tests. Current fixed-Recovery OTA protocol support is a known firmware gap.

Telink SDK components, the prebuilt library and TC32 are excluded from this public repository because local SDK files carry commercial/confidential-license notices. A clean public clone needs an authorized compatible SDK/toolchain before target compilation. See the repository root README, `../docs/OPEN_SOURCE_LAYOUT_CN.md`, and `../../THIRD_PARTY_NOTICES.md`.
