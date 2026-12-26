#pragma once
#include <stdint.h>

#define SETTINGS_MAGIC 0xB0A7C0DEu

/* 全 32 位字段，无结构体 padding，CRC 覆盖 crc 之前的全部字节 */
typedef struct
{
    uint32_t magic;
    uint32_t unix_time;
    uint32_t refresh_count;
    uint32_t refresh_minutes;
    uint32_t crc;
} settings_struct;

extern settings_struct settings;

uint8_t bowtz_board_record_load(uint8_t config[16]);
uint8_t bowtz_board_record_store(const uint8_t config[16]);
void init_flash(void);
void reset_settings_to_default(void);
void save_settings_to_flash(void);
uint32_t get_crc(void);

/* Stable BLE public address stored beside settings, outside the OTA bank. */
uint8_t bowtz_ble_identity_load(uint8_t mac[6]);
uint8_t bowtz_ble_identity_store(const uint8_t mac[6]);
uint8_t bowtz_ble_name_suffix_load(uint8_t suffix[6]);
void bowtz_ble_resolve_suffix(uint8_t suffix[6],const volatile uint8_t marker[10]);
uint8_t bowtz_ble_name_suffix_store(const uint8_t suffix[6]);
uint8_t bowtz_voltage_checkpoint_load(uint32_t *sampled_at,uint16_t *voltage_mv);
uint8_t bowtz_voltage_checkpoint_store(uint32_t sampled_at,uint16_t voltage_mv);
uint8_t bowtz_ota_recovery_marker_load(void);
uint8_t bowtz_ota_recovery_marker_store(uint8_t active);
uint8_t bowtz_ota_recovery_cancel_entry(void);
uint8_t bowtz_ota_recovery_cancel_entry(void);
