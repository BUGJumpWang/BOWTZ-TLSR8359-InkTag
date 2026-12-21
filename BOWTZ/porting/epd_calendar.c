#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "epd.h"
#include "reference_ui.h"
#include "epd_calendar.h"

extern uint8_t epd_update_state;

void epd_calendar_display(uint32_t local_unix_time, uint8_t ble_connected, uint8_t week_start)
{
    battery_reading_t current = *battery_get_reading();
    (void)ble_connected;
    if (epd_update_state) return;
    EPD_420_init();
    epd_buffer_clear();
    ref_ui_frame(0u, local_unix_time, &current);
    ref_ui_calendar_plane(0u, local_unix_time, week_start);
    EPD_420_write_plane(0x24u, epd_buffer, EPD_PLANE_SIZE);
    epd_buffer_clear();
    ref_ui_frame(1u, local_unix_time, &current);
    ref_ui_calendar_plane(1u, local_unix_time, week_start);
    EPD_420_write_plane(0x26u, epd_buffer, EPD_PLANE_SIZE);
    EPD_420_refresh_start();
    epd_update_state = 1u;
}
