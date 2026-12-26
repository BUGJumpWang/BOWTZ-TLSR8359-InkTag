# BOWTZ TLSR8359 firmware

This directory contains the active BOWTZ 4.2-inch HINK-E042A31-A1 / TLSR8359 target source. Current source release: **v5.3.9**. The repository root links to the project guide; current release notes are at [`../release/v5.3.9/README_CN.md`](../release/v5.3.9/README_CN.md).

- `firmware/src/`: active BOWTZ/TLSR application source.
- `firmware/static_src/`, `firmware/make/`: startup/link/build descriptions.
- `../porting/`: canonical App V2, rendering, telemetry and BLE identity source/tests.
- `../tools/`: build, resource-generation and BIN-validation scripts.

The [BOWTZ updater](../ota_uploader/README.md) accepts the same complete BIN for TTL installation and two-stage BLE OTA. The normal application advertises as IKT_TL_ followed by a six-digit hexadecimal ID. Recovery appends _OTA. The SDK owns the dual-bank switch after validation.

Telink SDK components, prebuilt libraries and TC32 are excluded from Git because the vendor files carry commercial/confidential-license notices. Get a compatible authorized SDK and set `BOWTZ_TELINK_SDK_ROOT` before running [`../BUILD_WINDOWS.bat`](../BUILD_WINDOWS.bat). See [`../docs/OPEN_SOURCE_LAYOUT_CN.md`](../docs/OPEN_SOURCE_LAYOUT_CN.md).
