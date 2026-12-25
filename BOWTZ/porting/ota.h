#pragma once
#include <stdint.h>

#define BOWTZ_OTA_MAX_FW_SIZE_K 192

/* Configure the Telink multi-address boot map before BLE/system init. */
void bowtz_ota_configure_early(void);

/* Register callbacks and clear the inactive OTA bank on cold boot. */
void bowtz_ota_init(void);

/* Persist and expose the normal-firmware Recovery role. */
void bowtz_ota_recovery_init(void);
uint8_t bowtz_ota_recovery_active(void);
uint8_t bowtz_ota_recovery_enter(void);
uint8_t bowtz_ota_recovery_cancel_entry(void);
uint8_t bowtz_ota_recovery_schedule_reboot(void);
uint8_t bowtz_ota_recovery_transfer_started(void);
uint8_t bowtz_ota_recovery_process(void);

uint8_t bowtz_ota_staged_image_valid(uint32_t total);
uint8_t bowtz_ota_staged_verify_begin(uint32_t total);
uint8_t bowtz_ota_staged_verify_step(uint32_t *verified,uint32_t *total);
void bowtz_ota_running_image(uint32_t *size,uint32_t *checksum);
