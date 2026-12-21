# BOWTZ InkTag App V2 / TLSR8359 port

Target: BOWTZ 4.2-inch HINK-E042A31-A1, 400×300 BWR, TLSR8359F512ET32. The public HSEL TLSR application source is not included upstream. This tree reuses the published App V2 common protocol/codec source, preserves the BOWTZ panel/board bindings, and implements the Telink adapter. Upstream license and notice stay under `upstream/ink-tag-nrf52811/`.

## Current implementation

- InkTag App V2 GATT handshake, device identity/status, time/profile, display modes, direct two-plane upload, CRC32, PackBits and correlated completion events.
- Chinese Gregorian/lunar calendar, 2000–2099 lunar/solar-term tables, reference clock, and modern rounded capsule time digits.
- TLSR ADC MCU-supply voltage, internal chip temperature and estimated battery percentage, exposed in UI, GET_STATUS and standard GATT telemetry.
- Stable public BLE MAC stored at `0x78120` outside the cold-boot OTA erase range. Advertisement address and `IKT_TL_` name suffix derive from the same six-byte record. Settings-sector rewrites preserve the record.
- Full-screen B/W/R refresh is the supported default. Experimental B/W differential refresh uses the reference previous-frame data polarity, avoids SWRESET during normal updates, and falls back to a full B/W/R refresh if high-active BUSY does not assert after the differential trigger. Physical HINK partial-refresh compatibility is still unverified.
- CLEARED and directly uploaded/static images remain held; clock/calendar resume their own update cadence after BLE disconnect.

Capabilities not implemented or advertised include stored image resources/slideshow, NFC, Find My, Pro activation/security, signed InkTag Recovery, custom settings/layout, and hardware-qualified panel partial refresh. See `PROTOCOL_AUDIT.md`, `docs/telemetry_v5_3_1.md` and `release/v5.3.5/README_CN.md`.

## Build sources and licensed local dependencies

`apply_overlay.py` copies the canonical port sources into a fresh owner-provided BOWTZ v1.1.1 tree. The active target is `tlsr8359/firmware/`. The public repository intentionally excludes the Telink SDK components, prebuilt library, TC32 toolchain, local caches, and generated binaries. They remain available on the maintainer's workstation through `.gitignore`. Obtain a compatible SDK/compiler from an authorized source and set `BOWTZ_TELINK_SDK_ROOT` as documented in `BOWTZ/README.md`; a clean public clone cannot produce the embedded firmware until these prerequisites are supplied.

The SDK files in the local development tree contain Telink confidential/commercial-license headers and are not copied into this project repository. The shared InkTag files retain upstream AGPL-3.0-only notices. See `THIRD_PARTY_NOTICES.md`.

## Tests

Run `BOWTZ/porting/tests/run-host-tests.sh` on a POSIX host with Python 3 and a C compiler. The suite covers portable protocol/rendering/storage logic. SDK-bound translation-unit syntax checking runs when a local Telink SDK snapshot is available and prints a skip on a clean public clone. Host tests do not replace TC32 compilation or physical hardware testing.

The Windows TC32 build commands are `BOWTZ/BUILD_WINDOWS.bat` and `python BOWTZ/tools/build_reference_ui.py`; the latter builds both v5.3.5 display variants.
