# BOWTZ BLE protocol notes (TLSR8359 v5.2 baseline)

The active firmware exposes two BLE application layers:

1. InkTag App V2 service: device control, time, display profile and direct image transfer.
2. Telink native OTA service: independent firmware-upgrade channel.

## InkTag App V2 service

- Service: `62750001-d828-918d-fb46-b6c11c675aec`
- Command/status: `62750002-d828-918d-fb46-b6c11c675aec`
- Version: `62750003-d828-918d-fb46-b6c11c675aec`
- Advertising name prefix: `IKT_TL_`

Use the compatible InkTag App V2 client for normal tag operations. The official client's OTA/Recovery path is not assumed compatible with this custom BOWTZ target.

## Telink Legacy OTA service

- Service: `00010203-0405-0607-0809-0a0b0c0d1912`
- OTA data characteristic: `00010203-0405-0607-0809-0a0b0c0d2b12`
- Characteristic properties: Read, Notify, Write Without Response. A CCC descriptor enables the result notification.

The OTA characteristic delegates directly to the TLSR8359 SDK's `otaWrite` / `otaRead`. Data transfer follows Telink Legacy OTA framing. Do not use the former private Nordic command `05 A5`, nRF DFU, GPREGRET, S132 or `nrfutil` instructions with this MCU.

Use `ota_uploader/index.html` for uploads; see [`ota.md`](ota.md) for the packet format, Flash map, build checks and safety limitations.
