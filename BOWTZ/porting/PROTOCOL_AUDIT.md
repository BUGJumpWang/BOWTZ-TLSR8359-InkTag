# InkTag V2 protocol audit — public CLI source

Audit date: 2026-11-12
Upstream repository: https://github.com/solar2ain/ink-tag
Inspected upstream CLI files:
- `cli/src/inktag_cli/protocol.py` (blob `89ede1b936bc698ff82c22d548dd94681a58eda7`)
- `cli/src/inktag_cli/generated_commands_v2.py` (blob `82bc8e046f92534fd8e31fc9a72499aa60420dec`)
- `cli/src/inktag_cli/transport.py` (blob `810b438285ed4238c68221b4914171300b5cb039`)

This is a protocol audit from published host-side Python source. It is not firmware source and does not prove BOWTZ interoperability until implemented and tested against the WebUI.

## GATT and device discovery

- Service: `62750001-d828-918d-fb46-b6c11c675aec`
- Command write + notify characteristic: `62750002-d828-918d-fb46-b6c11c675aec`
- Version read characteristic: `62750003-d828-918d-fb46-b6c11c675aec`
- Recognized advertised name prefixes: `IKT_` and legacy `InkTag_`.
- The CLI selects devices by recognized name/service; it checks the service UUID and both required characteristics.
- Version characteristic: byte 0 is protocol version `0x10`; bytes 1..3 are firmware major/minor/patch. The CLI rejects other protocol versions.

The device must expose the command characteristic for both writes and notifications. A matching service UUID/name alone is not sufficient.

## V2 request and response envelope

Protocol version: `0x10`.
Request header: 3 bytes `[opcode, transaction_id, flags]`, followed by operation-specific payload.
- Transaction IDs are nonzero 1..255 and must not be reused while pending.
- Semantic request flags: NONE=0x00, CONFIRM=0x01, FORCE=0x02. The release
  wire byte also carries the App V2 frame tag in its upper bits; the shared
  release helper encodes it as 0x10 | semantic_flags (NONE is sent as 0x10,
  not a bare 0x00). The BOWTZ adapter uses the upstream release parser.
- A normal response notification is `[opcode, transaction_id, status, payload...]`.
- The response opcode must match the pending request; status must be OK (0x00).
- The CLI writes the request to the command characteristic and waits for a notification; ATT write response alone is not command completion.

Event notification envelope:
`[event_opcode, 0x00, status, originating_command_opcode, originating_transaction_id, payload...]`.
Known event opcodes:
- READY 0xE0
- PROGRESS 0xE1
- COMPLETE 0xE2
- STATUS_CHANGED 0xE3
- LOG 0xE4
- INPUT 0xE5
- ERROR 0xE6
- RESOURCE_CHANGED 0xE7
- DEVICE_CHANGED 0xE8

For long operations, COMPLETE is correlated by original command opcode and transaction ID. PROGRESS and other events must not be mistaken for ordinary command responses.

## Required connection handshake (as observed in CLI)

1. Scan and select a peripheral advertising an accepted name and InkTag service.
2. Connect and discover GATT services/characteristics.
3. Read Version characteristic; require protocol 0x10 and at least four bytes.
4. Enable notifications on the command characteristic.
5. Send HELLO (0x01). Response must be at least 6 bytes; byte 0 is structure version 1, byte 1 is protocol version 0x10, then little-endian uint16 frame size and uint16 write payload size.
6. Send GET_CAPABILITIES (0x02). Response must be at least 17 bytes and structure version 1. Capability bitmap is little-endian uint32 at offset 1; display-mode mask uint16 at offset 5; display-action mask uint16 at offset 7; name/label maximum lengths at offsets 13/14; capability-extension bitmap uint32 at offset 24 when the response is at least 28 bytes.
7. Send GET_DEVICE_INFO (0x03). Response structure version 1, minimum 23 bytes plus board/name/label strings. The lengths are bytes 1..3; immutable BLE address validity/value at byte 4 and bytes 5..10; application version/size/checksum uint32 fields at offsets 11, 15 and 19.
8. Send GET_SCREEN_PROFILE (0x07), GET_TIME (0x05), and optional supported settings/capability reads. Do not invent defaults when a command is rejected.
9. Only advertise capabilities that the firmware really implements and can safely operate.

The official client may perform authentication/password initialization and status/health reads after the identity handshake. BOWTZ must not advertise security/activation/password/owner capabilities until the corresponding security protocol and protected storage are implemented.

## Command opcode registry

The following opcodes are defined by the published `generated_commands_v2.py`. Their presence in the registry does not mean every board supports them.

| Opcode | Name |
| ---: | --- |
| 0x01 | HELLO |
| 0x02 | GET_CAPABILITIES |
| 0x03 | GET_DEVICE_INFO |
| 0x04 | GET_STATUS |
| 0x05 | GET_TIME |
| 0x06 | SET_TIME |
| 0x07 | GET_SCREEN_PROFILE |
| 0x08 | SET_SCREEN_PROFILE |
| 0x09 | SET_DISPLAY_MODE |
| 0x0A | DISPLAY_ACTION |
| 0x0B | CANCEL |
| 0x0C | GET_SETTINGS |
| 0x0D | SET_SETTINGS |
| 0x0E | SYSTEM_ACTION |
| 0x0F | GET_HEALTH |
| 0x10 | TRANSFER_BEGIN |
| 0x11 | TRANSFER_WRITE |
| 0x12 | TRANSFER_COMMIT |
| 0x13 | TRANSFER_ABORT |
| 0x14 | GET_TRANSFER_STATUS |
| 0x15 | GET_GUI_ASSET_INFO |
| 0x18 | GET_RESOURCE_INFO |
| 0x19 | LIST_RESOURCES |
| 0x1A | READ_RESOURCE |
| 0x1B | DELETE_RESOURCE |
| 0x1C | CLEAR_RESOURCES |
| 0x1D | SET_RESOURCE_ALIAS |
| 0x1E | SET_IMAGE_METADATA |
| 0x20 | GET_INPUT_CONFIG |
| 0x21 | SET_INPUT_CONFIG |
| 0x22 | GET_IO_CONFIG |
| 0x23 | SET_IO_CONFIG |
| 0x24 | GET_INDICATOR_CONFIG |
| 0x25 | SET_INDICATOR_CONFIG |
| 0x28 | GET_NFC_CAPABILITIES |
| 0x29 | GET_NFC_STATUS |
| 0x2A | GET_NFC_NDEF |
| 0x2B | SET_NFC_NDEF |
| 0x30 | GET_LAYOUT_CAPABILITIES |
| 0x31 | VALIDATE_LAYOUT |
| 0x32 | ACTIVATE_LAYOUT |
| 0x33 | GET_LAYOUT_STATUS |
| 0x40 | GET_ACTIVATION_STATUS |
| 0x41 | SET_ACTIVATION_CODE |
| 0x42 | GET_SECURITY_INFO |
| 0x43 | GET_ACTIVATION_REQUEST |
| 0x44 | GET_OWNER_CHALLENGE |
| 0x45 | AUTHORIZE_OWNER_ACTION |
| 0x46 | GET_DEVICE_PASSWORD_STATUS |
| 0x47 | GET_DEVICE_PASSWORD_CHALLENGE |
| 0x48 | AUTHORIZE_DEVICE_PASSWORD |
| 0x49 | SHOW_PASSWORD_DEVICE_INFO |
| 0x50 | GET_FIND_CAPABILITIES |
| 0x51 | GET_FIND_CONFIG |
| 0x52 | SET_FIND_CONFIG |
| 0x53 | FIND_ACTION |
| 0x54 | GET_FIND_OWNER_STATUS |
| 0x55 | BEGIN_FIND_OWNER_ROTATION |
| 0x56 | STAGE_FIND_OWNER_ROTATION |
| 0x57 | COMMIT_FIND_OWNER_ROTATION |
| 0x58 | ABORT_FIND_OWNER_ROTATION |
| 0x70 | LIST_TESTS |
| 0x71 | RUN_TEST |
| 0x72 | GET_TEST_STATUS |
| 0x73 | OPEN_DEBUG_SESSION |
| 0x74 | DEBUG_EXECUTE |
| 0x75 | DEBUG_READ |
| 0x76 | CLOSE_DEBUG_SESSION |
| 0x77 | ABORT_DEBUG_OPERATION |

Status values include OK=0x00, UNKNOWN_COMMAND=0x01, UNSUPPORTED=0x02, INVALID_REQUEST=0x03, INVALID_STATE=0x04, BUSY=0x05, TIMEOUT=0x06, NOT_FOUND=0x07, NO_SPACE=0x08, CHECKSUM_ERROR=0x09, INCOMPATIBLE=0x0A, IO_ERROR=0x0B, PERSISTENCE_ERROR=0x0C, DENIED=0x0D, LOCKED=0x0E, CANCELLED=0x0F, INTERNAL_ERROR=0x10, RETRY_REQUIRED=0x11, LOW_POWER=0x12.

## Capability reporting

The client uses a 32-bit capability bitmap. Important bits:
- TIME 0x00000001
- SCREEN_PROFILE 0x00000002
- DIRECT_TRANSFER 0x00000004
- RESOURCES 0x00000008
- SLIDESHOW 0x00000010
- DEVICE_NAME 0x00000020
- DEVICE_LABEL 0x00000040
- TELEMETRY 0x00000080
- INPUT 0x00000100
- IO 0x00000200
- INDICATOR 0x00000400
- NFC 0x00000800
- LAYOUT 0x00001000
- ACTIVATION 0x00002000
- FIND 0x00004000
- TEST 0x00008000
- DEBUG 0x00010000
- OTA_RECOVERY 0x00020000
- HEALTH 0x00100000
- EXPERIMENTAL_FIND 0x00200000
- DEVICE_INFO_QR 0x00400000
- GUI_ASSET_UPDATE 0x00800000
- TRANSFER_PACKBITS_RLE 0x01000000
- RESOURCE_ALIAS 0x02000000
- OWNER_AUTHORIZATION 0x04000000
- DEVICE_PASSWORD 0x08000000
- IMAGE_METADATA 0x10000000
- PIN_CONFIG 0x40000000
- CLOCK_PARTIAL_REFRESH 0x80000000

BOWTZ should initially advertise only the capabilities actually implemented. In particular, do not claim NFC, Find, activation, owner authorization, device password, GUI update or OTA/Recovery merely to make WebUI buttons appear.

## Image transfer facts confirmed from the public transport client

- TRANSFER_WRITE carries a little-endian uint32 logical offset.
- For compressed chunks, the client also writes a little-endian uint16 decoded length before the encoded chunk bytes.
- Chunks are sequential; the host uses GET_TRANSFER_STATUS after an unobserved write ACK and checks active object, transaction ID, total size and exact written offset before deciding whether the previous chunk landed.
- TRANSFER_COMMIT may be followed by a long panel waveform. A lost/delayed ACK is ambiguous; the client queries transfer status and waits for the correlated COMPLETE event instead of blindly replaying COMMIT.
- TRANSFER_BEGIN, TRANSFER_COMMIT, transfer descriptors, CRC and codecs require their exact payload definitions from the upstream Python source before implementation. Do not guess their field offsets from the opcode names.

## BOWTZ-specific policy

- Keep the tested v1.1.1 screen driver and its pin mapping unchanged.
- Use a new BOWTZ board ID/profile and encode the exact screen profile after confirming the matching controller/recipe enum and rule.
- The official HSEL 4.2-inch pin mapping is not the BOWTZ mapping.
- Read actual Flash JEDEC density before selecting image slots, transfer staging or OTA partitions.
- Start with BLE identity/handshake/capabilities/status/time, then direct image transfer and display, then resources/slots/slideshow and screen settings.
- Do not port NFC (no established NFC hardware), Find My, Pro activation/security or signed Recovery until their prerequisites are independently implemented and verified.

## BOWTZ branch implementation status

The v5.3.6 bowtz-inktag-port firmware implements a Telink GATT adapter,
identity/handshake, capabilities/status/time, fixed BOWTZ screen profile,
CLOCK/CALENDAR/DEVICE_INFO/CLEAR/DIRECT_IMAGE modes, Recovery entry via
SYSTEM_ACTION/OTA_RECOVERY, REFRESH/SLEEP actions, direct-frame transfer with
CRC32/PackBits, and correlated COMPLETE events for transfer and display-mode
operations. Recovery entry is a separately selected role transition parsed and
acknowledged by the App V2 adapter; the firmware persists its role marker and
re-advertises with an _OTA suffix. It uses the existing Telink Legacy BLE
OTA GATT writer. The official partial-refresh BIN is packaged unchanged inside
a CRC-only WebUI ZIP, but the standalone WebUI fixed-Recovery service and
status protocol are not implemented in this firmware. Do not use that ZIP for
a device transfer yet. The C7 clock path uses WZBZ-style fixed-delay completion
and no longer gates on BUSY; a nonresponsive panel will not auto-fallback. Native Recovery progress reads the Telink header length
and counts accepted native OTA frames; it does not perform application writes
or verify boot. The native DEVICE_INFO mode is a simple
firmware-rendered information page; it is distinct from a QR/device-details
bitmap rendered and sent by an InkTag client as a static DIRECT_IMAGE. The
firmware does not advertise DEVICE_INFO_QR and accepts only DIRECT_FRAME
transfers. The original uploaded bitmap is not overlaid or regenerated by the
firmware. CLOCK waits until the legacy renderer starts an EPD BUSY cycle and
the existing handler later clears it. SET_TIME accepts week-start 0..6.
GET_STATUS does not claim an unmeasured battery-voltage value.

Not implemented: persistent image resources, slideshow, custom settings/layout,
NFC, Find/security/password/activation, publisher-signed Recovery verification,
or InkTag signed OTA. Recovery admission and native Telink Legacy OTA are
implemented, but CRC is not publisher authentication. The standalone WebUI
source is not in this checkout; its bundled package requires a fixed-Recovery
GATT protocol not yet implemented by BOWTZ. The _OTA identity matches its
name convention but does not establish transfer compatibility.

GitHub Actions run 43111350149 (commit be5c5d6) passed all host checks:
patcher/idempotency, protocol core, codec, display-completion state machine,
RGB simulation, combined tests and overlay packaging. These are host tests,
not a TC32 target build. No target binary, live WebUI BLE test, or physical
panel refresh test is claimed yet.
