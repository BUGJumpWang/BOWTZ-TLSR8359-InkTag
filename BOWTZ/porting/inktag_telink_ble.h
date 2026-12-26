#pragma once

#include <stdint.h>

void inktag_telink_ble_process(void);
uint8_t inktag_telink_gallery_process(void);
void inktag_telink_gallery_quiesce(void);
void inktag_telink_ble_connect(void);
void inktag_telink_ble_disconnect(void);
uint8_t inktag_telink_hello_pending(void);
uint8_t inktag_telink_auto_refresh_held(void);
/* True while a manual RGB test or protocol status pulse needs stable GPIO. */
uint8_t inktag_telink_led_output_active(void);
int inktag_telink_ble_write(void *packet);

/* True while the current display is a user-supplied static frame/clear. */
uint8_t inktag_telink_static_display_active(void);

/* Display-mode helpers used by the existing BOWTZ main loop. */
uint8_t inktag_telink_calendar_active(void);
uint8_t inktag_telink_device_info_active(void);
uint8_t inktag_telink_recovery_active(void);
void inktag_telink_ble_set_recovery_mode(uint8_t active);
uint8_t inktag_telink_week_start(void);
