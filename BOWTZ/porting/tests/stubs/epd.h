#pragma once
#include <stdint.h>
#define EPD_WIDTH 400
#define EPD_HEIGHT 300
#define EPD_LINE_BYTES 50
#define EPD_PLANE_SIZE 15000
extern uint8_t epd_buffer[EPD_PLANE_SIZE];
void epd_buffer_clear(void);
void epd_pixel(int16_t x, int16_t y);
void EPD_420_init(void);
void EPD_420_write_plane(uint8_t cmd, const uint8_t *buf, int size);
void EPD_420_refresh_start(void);
void epd_display_calendar(uint32_t local_unix_time,uint8_t ble_connected,uint8_t week_start);
