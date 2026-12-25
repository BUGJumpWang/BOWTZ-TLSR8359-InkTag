#pragma once
#include <stdint.h>
#include "reference_calendar.h"
#include "battery.h"

#ifndef BOWTZ_CLOCK_PARTIAL_REFRESH
#define BOWTZ_CLOCK_PARTIAL_REFRESH 0
#endif
#define REF_CLOCK_X 16u
#define REF_CLOCK_Y 83u
#define REF_CLOCK_W 368u
#define REF_CLOCK_H 120u
#define REF_CLOCK_FULL_EVERY 5u
#define REF_STATUS_PARTIAL_X 48u
#define REF_STATUS_PARTIAL_Y 8u
#define REF_STATUS_PARTIAL_W 352u
#define REF_STATUS_PARTIAL_H 224u
#define REF_OTA_PARTIAL_X 32u
#define REF_OTA_PARTIAL_Y 8u
#define REF_OTA_PARTIAL_W 368u
#define REF_OTA_PARTIAL_H 224u

void ref_ui_pixel(int16_t x,int16_t y,uint8_t ink);
void ref_ui_rect(int16_t x,int16_t y,int16_t w,int16_t h,uint8_t ink);
void ref_ui_round_rect(int16_t x,int16_t y,int16_t w,int16_t h,uint8_t radius,uint8_t ink);
int16_t ref_ui_text_width(const char *text,uint8_t size);
int16_t ref_ui_text(const char *text,int16_t x,int16_t y,uint8_t size,uint8_t ink);
void ref_ui_frame(uint8_t plane,uint32_t unix_time,const battery_reading_t *reading);
void ref_ui_clock_frame(uint8_t plane,uint32_t unix_time,const battery_reading_t *reading);
void ref_ui_telemetry_text(const battery_reading_t *reading,char *text);
void ref_ui_logo(uint8_t plane,int16_t x,int16_t y,uint8_t size);
void ref_ui_clock_digits(uint32_t unix_time);
void ref_ui_calendar_plane(uint8_t plane,uint32_t unix_time,uint8_t week_start);
void ref_ui_device_info_frame(uint8_t plane,const battery_reading_t *reading,
                              const uint8_t mac[6],uint32_t fw_version);
void ref_ui_ota_frame(uint8_t plane,uint8_t percent,uint32_t received_bytes,
                      uint32_t total_bytes,uint8_t total_known,uint8_t failed,
                      const battery_reading_t *reading);
void ref_ui_ota_frame_text(uint8_t plane,uint8_t percent,uint32_t received_bytes,
                           uint32_t total_bytes,uint8_t total_known,const char *message,
                           const battery_reading_t *reading);
void ref_ui_ota_frame_text(uint8_t plane,uint8_t percent,uint32_t received_bytes,
                           uint32_t total_bytes,uint8_t total_known,const char *message,
                           const battery_reading_t *reading);
void ref_ui_recovery_frame(uint8_t plane,uint8_t percent,uint32_t received_bytes,
                           uint32_t total_bytes,uint8_t total_known,uint8_t failed,
                           const battery_reading_t *reading);
