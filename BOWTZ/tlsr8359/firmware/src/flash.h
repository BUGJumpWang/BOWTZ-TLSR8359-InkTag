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

void init_flash(void);
void reset_settings_to_default(void);
void save_settings_to_flash(void);
uint32_t get_crc(void);

/* Stable BLE public address stored beside settings, outside the OTA bank. */
uint8_t bowtz_ble_identity_load(uint8_t mac[6]);
uint8_t bowtz_ble_identity_store(const uint8_t mac[6]);
