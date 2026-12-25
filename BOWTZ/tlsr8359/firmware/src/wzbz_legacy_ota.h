#pragma once
#include <stdint.h>

#define WZBZ_LEGACY_OTA_MAX_SIZE 0x30000u
#define WZBZ_LEGACY_OTA_STAGE_BASE 0x40000u
#define WZBZ_LEGACY_OTA_MAX_CHUNK 240u

/* Parent integration must provide WZBZ_OTA_CMD_OUT_DP_H for OTA characteristic 0x331F. */
#ifndef WZBZ_OTA_CMD_OUT_DP_H
/* TODO(parent): define the dedicated WZBZ OTA notification handle. */
#endif

/* Legacy APPLY erases/replaces active image at 0x00000 from 0x40000 staging.
 * Power loss during erase/copy can permanently brick the device. */
extern uint8_t wzbz_legacy_ota_ccc[2];
void wzbz_legacy_ota_write(void *packet);
void wzbz_legacy_ota_process(void);
uint8_t wzbz_legacy_ota_active(void);
