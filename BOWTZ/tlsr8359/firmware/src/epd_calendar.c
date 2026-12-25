#include <stdint.h>
#include "epd.h"
#include "epd_calendar.h"

void epd_calendar_display(uint32_t local_unix_time,uint8_t ble_connected,uint8_t week_start)
{
    epd_display_calendar(local_unix_time,ble_connected,week_start);
}
