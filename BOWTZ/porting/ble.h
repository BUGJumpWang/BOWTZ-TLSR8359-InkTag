#pragma once

#include <stdbool.h>
#include <stdint.h>

void init_ble(void);
uint8_t bowtz_ble_apply_suffix(const uint8_t suffix[6]);
void set_adv_data(int16_t temp, uint8_t battery_level, uint16_t battery_mv);
bool ble_get_connected(void);
bool ble_get_ota_started(void);
void ble_update_telemetry(void);
void ble_send_temp(int16_t temp); /* signed hundredths of a degree Celsius */
void ble_send_battery(uint8_t value);
void blt_pm_proc(void);

int RxTxWrite(void *p);
void ble_set_connection_speed(uint16_t speed);
void ble_note_handshake_complete(void);

#define INKTAG_DEVICE_NAME_MAX_BYTES 18u
extern uint8_t inktag_device_name_plain[INKTAG_DEVICE_NAME_MAX_BYTES];
extern uint8_t inktag_device_name_length;
