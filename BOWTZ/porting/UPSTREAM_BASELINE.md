# InkTag upstream baseline for the BOWTZ TLSR8359 port

Audit date: 2026-11-12
Upstream: https://github.com/solar2ain/ink-tag
Latest inspected release: v0.2.1-20261107.1 (commit 0113c92)

## Important correction: what is and is not published

The upstream repository README describes the project as supporting TLSR8359 (HS9118), and release v0.2.1 includes a TLSR8359 HSEL firmware target. This is not the same as publishing the TLSR8359 application source.

The upstream `firmware/tlsr8359_hsel/README.md` explicitly calls that directory a "tools-only plaintext flashing tools" package. It provides host-side programmer tools/configurations and expects the user to supply an external compatible signed `app-full.zip`. It does not provide the TLSR8359 application source or build system.

Upstream `LICENSING.md` explicitly says the compiled WebUI is distributed without a promise to provide its source, and the private firmware source is not provided. `release-materials.md` says the CLI Python source is inspectable, but compiled renderer source/rebuild materials are incomplete. Therefore:
- Do not claim that the full TLSR8359 InkTag firmware source is available.
- Do not claim that the WebUI source is available.
- The public CLI Python source, documentation, board configurations, protocol-facing behavior, and release binaries can still be used as references for a clean-room compatible BOWTZ implementation.
- The official HSEL firmware binary is not a source base and must never be flashed to BOWTZ.

References:
- https://github.com/solar2ain/ink-tag/blob/main/README.md
- https://github.com/solar2ain/ink-tag/blob/main/LICENSING.md
- https://github.com/solar2ain/ink-tag/blob/main/release-materials.md
- https://github.com/solar2ain/ink-tag/blob/main/firmware/tlsr8359_hsel/README.md
- https://github.com/solar2ain/ink-tag/releases/tag/v0.2.1-20261107.1

## Target hardware facts

BOWTZ target:
- TLSR8359F512ET32, actual flash density still needs JEDEC verification.
- HINK-E042A31-A1, 400x300, black/white/red.
- Existing owner-tested v1.1.1 panel implementation must be retained.
- EPD pins: BUSY=PC6, RESET=PC5, D/C=PC4, CS=PB4, SCLK=PB1, MOSI=PA1.
- The owner's board trace and diode test indicate a common-anode RGB package; cathodes are active-low through individual 1 kOhm resistors to package pins 31/32/1, mapped to PD2/PD3/PD4. Keep channel order unnamed until the three colors are traced individually.

Official HSEL 4.2-inch profile pinout is different. Never copy HSEL GPIO definitions into BOWTZ.

## Official capability target

The upstream README describes these broad capabilities, conditional on actual device support:
- BLE discovery/connection and device information/status.
- Image upload and display; image slots and offline slideshow.
- Built-in calendar/clock/device-information pages.
- Screen profile, direction, pin/LED configuration, buttons/buzzer where present.
- Device diagnostics and time synchronization.
- OTA/Recovery where a matching, supported boot/recovery implementation exists.
- Advanced/Pro functions such as Find My, NFC actions, password, custom fonts and partial refresh are hardware/firmware/licensing dependent.

BOWTZ does not have NFC hardware established by current evidence. Do not expose NFC controls as supported. Find My requires separate capability and advertising/security work; it is not equivalent to ordinary BLE discovery. Pro activation/security and OTA must not be faked.

## Implementation strategy

This is a protocol-compatible port/reimplementation, not a binary transplant:
1. Extract the exact BLE request/reply behavior from the public CLI Python source and available documentation; record every opcode/body, response, notification, MTU/fragmentation rule and timeout.
2. Reuse the published WebUI-facing service UUIDs and discovery conventions, but do not rely on UUID/name alone. The GATT table, initial handshake, device identity, version, capability/status replies and notifications must match.
3. Implement the core BLE service on the BOWTZ TLSR SDK while preserving v1.1.1 display code.
4. Add image transfer with bounds checks, negotiated block size, integrity verification and safe flash staging based on measured JEDEC capacity.
5. Implement calendar/clock/device-info, slots/slideshow and settings only after their exact request/reply formats are verified.
6. Advertise unsupported capabilities honestly. NFC, Find My, signed Recovery/OTA and Pro-only operations stay disabled until their hardware and security prerequisites are implemented and tested.
7. Build with the matching Telink TC32 SDK/toolchain, then test progressively on the physical BOWTZ board.

## Current implementation status (v5.3.9)

The upstream-source facts above are historical. Current features, board-specific choices and limitations are documented in [port status](PORT_STATUS.md), [release notes](../release/v5.3.9/README_CN.md) and [build prerequisites](../docs/OPEN_SOURCE_LAYOUT_CN.md).
