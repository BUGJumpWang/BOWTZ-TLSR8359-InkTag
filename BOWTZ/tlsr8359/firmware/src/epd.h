#pragma once
#include <stdint.h>

#define EPD_WIDTH     400
#define EPD_HEIGHT    300
#define EPD_LINE_BYTES (EPD_WIDTH / 8)               /* 50 */
#define EPD_PLANE_SIZE (EPD_LINE_BYTES * EPD_HEIGHT) /* 15000 */

/* 面板驱动（UC8176） */
void EPD_420_init(void);
void EPD_420_write_plane(uint8_t cmd, const uint8_t *buf, int size);
void EPD_420_refresh_start(void);
void EPD_420_refresh(void);
void EPD_420_sleep(void);
uint8_t EPD_420_is_busy(void);

/* 帧缓存与绘图 */
extern uint8_t epd_buffer[EPD_PLANE_SIZE];
void epd_buffer_clear(void);
void epd_pixel(int16_t x, int16_t y);

/* Experimental SSD1683-compatible differential path; default build disables it. */
extern uint32_t EPD_420_generation;
void EPD_420_write_bw_previous(const uint8_t *buf);
void EPD_420_write_bw_window(const uint8_t *buf, uint16_t x, uint16_t y, uint16_t w, uint16_t h);
uint8_t EPD_420_refresh_bw_start(void);

/* 业务层 */
void epd_init(void);
void epd_display(uint32_t unix_time, uint8_t ble_connected, uint16_t battery_mv, uint8_t force_full);
uint8_t epd_state_handler(void);
