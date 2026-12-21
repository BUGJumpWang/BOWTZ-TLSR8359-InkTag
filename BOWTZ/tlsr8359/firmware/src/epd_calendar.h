#pragma once
#include <stdint.h>

/* Chinese month grid with lunar dates, solar terms and holiday labels.
 * week_start: 0=Sunday ... 6=Saturday; cold-boot default is Monday.
 */
void epd_calendar_display(uint32_t local_unix_time,
                          uint8_t ble_connected,
                          uint8_t week_start);
