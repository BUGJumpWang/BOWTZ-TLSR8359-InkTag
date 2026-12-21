#pragma once
#include <stdint.h>

/* InkTag V2 GATT identity for the BOWTZ TLSR8359 port.
 * UUID byte arrays use the little-endian order expected by Telink ATT tables.
 * This header does not enable the service until the complete V2 engine lands.
 */
#define INKTAG_PROTOCOL_VERSION       0x10u
#define INKTAG_DEVICE_NAME_PREFIX     "IKT_TL_"
#define INKTAG_MANUFACTURER_ID        0x04F7u
#define INKTAG_MANUFACTURER_MARKER_0  0x02u
#define INKTAG_MANUFACTURER_MARKER_1  0x03u
#define INKTAG_V2_HEADER_SIZE         3u
#define INKTAG_V2_OP_TRANSFER_BEGIN   0x10u
#define INKTAG_V2_OP_TRANSFER_WRITE   0x11u
#define INKTAG_V2_OP_TRANSFER_COMMIT  0x12u
#define INKTAG_V2_OP_TRANSFER_ABORT   0x13u

/* 62750001-d828-918d-fb46-b6c11c675aec */
static const uint8_t inktag_service_uuid128[16] = {
  0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x01,0x00,0x75,0x62
};
/* 62750002-d828-918d-fb46-b6c11c675aec */
static const uint8_t inktag_command_uuid128[16] = {
  0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x02,0x00,0x75,0x62
};
/* 62750003-d828-918d-fb46-b6c11c675aec */
static const uint8_t inktag_version_uuid128[16] = {
  0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x03,0x00,0x75,0x62
};
