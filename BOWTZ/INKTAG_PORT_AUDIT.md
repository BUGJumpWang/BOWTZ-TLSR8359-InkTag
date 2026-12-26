# BOWTZ / InkTag App V2 port audit (v5.3.6)

Historical source/hardware audit for the public InkTag App V2 port. The current build/test state is in [`porting/PORT_STATUS.md`](porting/PORT_STATUS.md); current release details are in [`release/v5.3.9/README_CN.md`](release/v5.3.9/README_CN.md).

## Target board

- MCU: TLSR8359F512ET32. The physical Flash density is not assumed from an HSEL board.
- Panel: BOWTZ HINK-E042A31-A1, 400×300 BWR. Exact controller IC is not independently identified.
- Tested BOWTZ pins: BUSY=PC6, RESET=PC5, D/C=PC4, CS=PB4, SCLK=PB1, MOSI=PA1.
- Preserve BOWTZ B/W and red plane polarity. Do not transplant HSEL screen GPIO definitions or images.

## BLE protocol facts

Legacy BOWTZ services included Telink OTA (`0x221F` / `0x331F`), an RX/TX service (`0x1F10` / `0x1F1F`) and a custom EPD service. Those are not the InkTag App V2 interface.

The App V2 service is `62750001-d828-918d-fb46-b6c11c675aec`; command/status is `62750002-d828-918d-fb46-b6c11c675aec`; version is `62750003-d828-918d-fb46-b6c11c675aec`. Device discovery uses an `IKT_` name prefix, service UUID and manufacturer data. The TLSR native Legacy OTA is separate from InkTag signed Recovery.

The current adapter implements handshake/device/status/time/profile, clock/calendar/clear/direct image modes, direct frame transfer with CRC32/PackBits, telemetry and selected display/indicator operations. Unsupported resource storage, slideshow, NFC, Find/security/activation and InkTag signed Recovery remain unadvertised.

## Hardware and storage constraints

- Current OTA alternate-bank erase range is `0x40000..0x77FFF`; settings and the stable BLE identity record are in sector `0x78000` (`0x78120` for the address record).
- The 4.2-inch direct image has two 15,000-byte monochrome planes. Keep Flash bounds and red-plane semantics explicit.
- HSEL profiles have different pins and layout assumptions; never flash an HSEL BIN to BOWTZ.
- Full B/W/R refresh is the default. B/W-only partial refresh remains experimental and has not been verified on the physical HINK panel.

## Source and license scope

The public InkTag repository supplies shared protocol/codec source, but not the complete proprietary TLSR application source. This project reuses the shared App V2 files under their retained AGPL-3.0-only notice and provides a BOWTZ/Telink implementation. Telink SDK components and TC32 are excluded from the public repository due to commercial/confidential license notices. See the repository-root [`THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md).
