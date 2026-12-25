#pragma once
#include <stdint.h>
#include "battery.h"
typedef uint8_t (*wzbz_timetable_get_byte_fn)(void *context, uint32_t index);
typedef struct {
    uint8_t scene;                 /* 0, 3, or 4 */
    uint8_t plane;                 /* 0 = black, 1 = red */
    uint32_t now_seconds;
    const battery_reading_t *reading;
    const char *mac_address;
    const char *device_address;
    const char *event_name;
    const uint8_t *event_bitmap;
    uint32_t event_time_seconds;
    uint8_t timetable_weekday;     /* JS getDay(): 0 none, 1 Monday .. 6 Saturday */
    wzbz_timetable_get_byte_fn timetable_get_byte;
    void *timetable_context;
} wzbz_scene_ui_input_t;
/* Draws into epd_buffer; caller owns clearing and panel I/O. */
uint8_t wzbz_scene_ui_render(const wzbz_scene_ui_input_t *input);
