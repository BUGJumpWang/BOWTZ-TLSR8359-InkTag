#pragma once
#include <stdint.h>
#include "reference_calendar.h"
#include "battery.h"

#ifndef BOWTZ_CLOCK_PARTIAL_REFRESH
#define BOWTZ_CLOCK_PARTIAL_REFRESH 0
#endif
#define REF_CLOCK_X 48u
#define REF_CLOCK_Y 88u
#define REF_CLOCK_W 304u
#define REF_CLOCK_H 144u
#define REF_CLOCK_FULL_EVERY 60u

void ref_ui_pixel(int16_t x,int16_t y,uint8_t ink);
void ref_ui_rect(int16_t x,int16_t y,int16_t w,int16_t h,uint8_t ink);
void ref_ui_round_rect(int16_t x,int16_t y,int16_t w,int16_t h,uint8_t radius,uint8_t ink);
int16_t ref_ui_text_width(const char *text,uint8_t size);
int16_t ref_ui_text(const char *text,int16_t x,int16_t y,uint8_t size,uint8_t ink);
void ref_ui_frame(uint8_t plane,uint32_t unix_time,const battery_reading_t *reading);
void ref_ui_telemetry_text(const battery_reading_t *reading,char *text);
void ref_ui_clock_digits(uint32_t unix_time);
void ref_ui_calendar_plane(uint8_t plane,uint32_t unix_time,uint8_t week_start);
