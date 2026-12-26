# BOWTZ InkTag App V2 / TLSR8359 port

Target: BOWTZ 4.2-inch HINK-E042A31-A1, 400×300 BWR, TLSR8359F512ET32. The public HSEL TLSR application source is not included upstream. This tree reuses the published App V2 common protocol/codec source, preserves the BOWTZ panel/board bindings, and implements the Telink adapter. Upstream license and notice stay under `upstream/ink-tag-nrf52811/`.

## Current implementation

[Release v5.3.9](../release/v5.3.9/README_CN.md) provides App V2 identity, time and display control, a Chinese calendar, a C7 clock, direct image transfer, ADC telemetry, configurable Bluetooth ID and two-stage dual-bank OTA. Use the [BOWTZ updater](../ota_uploader/README.md) for BLE or TX-SWS flashing. See [port status](PORT_STATUS.md) for hardware details and limitations.

## Build sources and licensed local dependencies

`apply_overlay.py` copies the canonical port sources into a fresh owner-provided BOWTZ v1.1.1 tree, patches the Telink OTA GATT writer wrapper, registers native OTA callbacks and configures the dual-bank layout before BLE startup. The active target is `tlsr8359/firmware/`. The public repository intentionally excludes the Telink SDK components, prebuilt library, TC32 toolchain, local caches, and generated binaries. They remain available on the maintainer's workstation through `.gitignore`. Obtain a compatible SDK/compiler from an authorized source and set `BOWTZ_TELINK_SDK_ROOT` as documented in `BOWTZ/README.md`; a clean public clone cannot produce the embedded firmware until these prerequisites are supplied.

The SDK files in the local development tree contain Telink confidential/commercial-license headers and are not copied into this project repository. The shared InkTag files retain upstream AGPL-3.0-only notices. See the notices under `upstream/` and `NOTO_SANS_SC_OFL.txt`.

## Tests

Run `BOWTZ/porting/tests/run-host-tests.sh` on a POSIX host with Python 3 and a C compiler. The suite covers portable protocol/rendering/storage logic. SDK-bound translation-unit syntax checking runs when a local Telink SDK snapshot is available and prints a skip on a clean public clone. Host tests do not replace TC32 compilation or physical hardware testing.

The Windows TC32 build commands are `BOWTZ/BUILD_WINDOWS.bat` and `python BOWTZ/tools/build_reference_ui.py`; the latter builds the single complete release BIN.
