# BOWTZ -> InkTag App V2 port status (v5.3.5)

Target: BOWTZ 4.2-inch HINK-E042A31-A1, 400x300 BWR, TLSR8359F512ET32. The display/board port keeps the owner-tested BOWTZ pin map. The public InkTag TLSR HSEL release does not include its application source; this project combines the published App V2 common protocol files with BOWTZ-specific rendering, Flash and Telink BLE source.

## Implemented

- InkTag App V2 GATT handshake, device identity/status, time/profile, clock/calendar/clear/direct-image modes, direct BWR frame transfer, CRC32, PackBits and transaction-correlated completion events.
- BLE battery percentage and signed centi-degree GATT temperature; MCU-supply voltage and internal temperature in the UI and GET_STATUS.
- Stable public BLE address persisted at 0x78120, outside the OTA-cleared alternate bank. Device address and IKT_TL_ suffix derive from that record; setting saves preserve it.
- CLOCK/CALENDAR resume their own refresh behavior after disconnect; CLEAR and direct uploaded images remain held.
- RGB pin map is board-tested: PD2=blue, PD3=red, PD4=green. Protocol activity pulses all channels together.
- Full-screen B/W/R refresh is the recommended/default path.

Not implemented or advertised: stored image resources, slideshow, NFC, Find, activation/password, custom settings/layout, InkTag signed OTA/Recovery and hardware-qualified partial refresh.

## Partial refresh investigation

The v5.3.5 experimental B/W differential path now writes old data to 0x26 with the reference source-image polarity and current inverted B/W data to 0x24. It does not reset the controller before an ordinary differential update. After the 0xDC trigger it checks the panel's documented high-active BUSY signal. If BUSY does not assert, it resets and performs a full B/W/R update in that same scheduled frame.

Host SPI tests verify old-frame polarity, expected physical pixel changes, controller-reset cadence, unchanged data outside the update window, red-plane restoration and the no-BUSY full-refresh fallback. A user reported that the previous partial binary caused no visible panel activity. The corrected binary has not yet been re-tested on the physical HINK panel, so partial compatibility remains unverified.

## Build and host validation

- v5.3.5 full and experimental partial variants were built and linked with the local Windows TC32 toolchain. BIN startup header, size limit and CRC32 checks passed.
- Complete host regression passes: BLE protocol, transfer/codec, UI, full/partial SPI model, BLE identity Flash persistence, OTA contract, telemetry, plane polarity and LED tests.
- 22 active C translation units pass Host GCC syntax-only checks on the developer workstation with a local SDK tree.
- Host tests do not establish hardware BLE compatibility, ADC calibration, e-paper waveform compatibility or OTA power-interruption safety.

Telink SDK components, its prebuilt library and TC32 compiler are excluded from this public source tree because the local SDK files identify commercial/confidential licensing terms. Obtain a compatible SDK/compiler through an authorized source and set BOWTZ_TELINK_SDK_ROOT before building a clean clone. See the root README, OPEN_SOURCE_LAYOUT_CN.md and THIRD_PARTY_NOTICES.md.
