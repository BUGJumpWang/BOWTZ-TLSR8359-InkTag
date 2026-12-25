# BOWTZ TLSR8359 firmware

This directory contains the active BOWTZ 4.2-inch HINK-E042A31-A1 / TLSR8359 target source. Current source release: **v5.3.41**. The repository root links to the project guide; current release notes are at [`../release/v5.3.41/README_CN.md`](../release/v5.3.41/README_CN.md).

- `firmware/src/`: active BOWTZ/TLSR application source.
- `firmware/static_src/`, `firmware/make/`: startup/link/build descriptions.
- `../porting/`: canonical App V2, rendering, telemetry and BLE identity source/tests.
- `../tools/`: build, resource-generation and BIN-validation scripts.

v5.3.41 adds a persistent InkTag fixed-Recovery handoff. After the normal application accepts Recovery entry, it advertises an _REC BLE name and renders the on-device Recovery page before OTA starts. Reconnect to that name and upload the complete normal-firmware BIN through the existing Telink dual-bank writer; no OTA-specific firmware is used. Full refresh remains recommended; the WebUI reconnect path and Recovery handoff still need validation against the deployed InkTag WebUI and physical HINK device.

Telink SDK components, prebuilt libraries and TC32 are excluded from Git because the vendor files carry commercial/confidential-license notices. Get a compatible authorized SDK and set `BOWTZ_TELINK_SDK_ROOT` before running [`../BUILD_WINDOWS.bat`](../BUILD_WINDOWS.bat). See [`../docs/OPEN_SOURCE_LAYOUT_CN.md`](../docs/OPEN_SOURCE_LAYOUT_CN.md).
