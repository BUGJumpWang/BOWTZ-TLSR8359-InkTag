# BOWTZ InkTag App V2 / TLSR8359 port

Target: BOWTZ 4.2-inch HINK-E042A31-A1, 400×300 BWR, TLSR8359F512ET32. The public HSEL TLSR application source is not included upstream. This tree reuses the published App V2 common protocol/codec source, preserves the BOWTZ panel/board bindings, and implements the Telink adapter. Upstream license and notice stay under `upstream/ink-tag-nrf52811/`.

## Current implementation

- InkTag App V2 GATT handshake, device identity/status, time/profile, display modes, direct two-plane upload, CRC32, PackBits and correlated completion events.
- Chinese Gregorian/lunar calendar, 2000–2099 lunar/solar-term tables, reference clock, and modern rounded capsule time digits. v5.3.7 fits wide Latin glyphs into fixed 6px/8px cells so footer device-name and INKTAG letters retain their right-edge strokes.
- TLSR ADC MCU-supply voltage, internal chip temperature and estimated battery percentage, exposed in UI, GET_STATUS and standard GATT telemetry.
- Stable public BLE MAC stored at `0x78120` outside the cold-boot OTA erase range. Advertisement address and `IKT_TL_` name suffix derive from the same six-byte record. Settings-sector rewrites preserve the record.
- v5.3.8 keeps the native Telink dual-bank Legacy OTA writer and adds an InkTag-branded screen showing accepted-block progress, BIN header size, percentage, temperature and battery. Clock/calendar telemetry refreshes use the same optional B/W differential engine; HINK partial waveforms remain unqualified on hardware.
- Full-screen B/W/R refresh is the supported default. Experimental B/W differential refresh uses matching active-low encoding for previous 0x26 and current 0x24 buffers, updates clock/calendar and the top-right telemetry area, avoids SWRESET during ordinary partial updates, and falls back to a full refresh if high-active BUSY does not assert. The previous experiment encoded old/current frames differently and produced a strange hardware image. The rebuilt host SPI model checks pixels; the HINK panel controller/waveform remains unverified.
- v5.3.8 keeps native Telink dual-bank Legacy OTA and renders an InkTag-branded on-device update screen with accepted-block progress, total image size, temperature and battery. Initial/error screens use full refresh; intermediate progress uses experimental differential refresh.
- CLEARED and directly uploaded/static images remain held; clock/calendar resume their own update cadence after BLE disconnect.

Stored image resources/slideshow, NFC, Find My, Pro activation/security, custom settings/layout, publisher-signed Recovery verification and hardware-qualified panel partial refresh are not implemented. Fixed InkTag Recovery entry and native Telink full-BIN OTA are implemented in v5.3.41 and later; a device on v5.3.39 or earlier needs one initial application upgrade before it can request Recovery. OTA is CRC-protected, not publisher-signed. Recovery mode appends _REC to the normal IKT_TL_ identity and has an on-device waiting/progress page. The external InkTag WebUI is not in this source tree, so it must be verified to select/reconnect to the advertised _REC identity. See `PROTOCOL_AUDIT.md`, `docs/telemetry_v5_3_1.md` and `release/v5.3.41/README_CN.md`.

## Build sources and licensed local dependencies

`apply_overlay.py` copies the canonical port sources into a fresh owner-provided BOWTZ v1.1.1 tree, patches the Telink OTA GATT writer wrapper, registers native OTA callbacks and configures the dual-bank layout before BLE startup. The active target is `tlsr8359/firmware/`. The public repository intentionally excludes the Telink SDK components, prebuilt library, TC32 toolchain, local caches, and generated binaries. They remain available on the maintainer's workstation through `.gitignore`. Obtain a compatible SDK/compiler from an authorized source and set `BOWTZ_TELINK_SDK_ROOT` as documented in `BOWTZ/README.md`; a clean public clone cannot produce the embedded firmware until these prerequisites are supplied.

The SDK files in the local development tree contain Telink confidential/commercial-license headers and are not copied into this project repository. The shared InkTag files retain upstream AGPL-3.0-only notices. See `THIRD_PARTY_NOTICES.md`.

## Tests

Run `BOWTZ/porting/tests/run-host-tests.sh` on a POSIX host with Python 3 and a C compiler. The suite covers portable protocol/rendering/storage logic. SDK-bound translation-unit syntax checking runs when a local Telink SDK snapshot is available and prints a skip on a clean public clone. Host tests do not replace TC32 compilation or physical hardware testing.

The Windows TC32 build commands are `BOWTZ/BUILD_WINDOWS.bat` and `python BOWTZ/tools/build_reference_ui.py`; the latter builds both v5.3.41 complete-firmware variants (full and partial experimental).
