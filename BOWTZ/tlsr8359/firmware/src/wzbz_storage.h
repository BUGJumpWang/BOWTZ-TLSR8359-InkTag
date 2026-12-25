#ifndef WZBZ_STORAGE_H
#define WZBZ_STORAGE_H
#include <stdint.h>
#define WZBZ_TABLE_RAW_SIZE 14800u
#define WZBZ_TABLE_PARTITION 0x70000ul
#define WZBZ_SETTINGS_PARTITION 0x74000ul
#define WZBZ_EVENT_COUNT 10u
#define WZBZ_LABEL_BITMAP_SIZE 192u
typedef struct { uint8_t month, day, calendar, kind; } wzbz_event_date_t;
typedef struct {
    wzbz_event_date_t events[WZBZ_EVENT_COUNT];
    uint8_t label_bitmaps[WZBZ_EVENT_COUNT][WZBZ_LABEL_BITMAP_SIZE];
    uint8_t countdown_slots[6];
    uint8_t week_start;
    int8_t temperature_offset;
    uint8_t power_settings[10];
    int16_t sleep_trim;
    int16_t awake_trim;
} wzbz_settings_t;
int wzbz_storage_begin(uint32_t encoded_capacity, uint32_t raw_crc32);
int wzbz_storage_write(uint32_t offset, const uint8_t *data, uint16_t length);
int wzbz_storage_finish(void);
int wzbz_storage_valid(void);
int wzbz_storage_read(uint32_t offset, uint8_t *data, uint16_t length);
int wzbz_settings_save(const wzbz_settings_t *settings);
int wzbz_settings_load(wzbz_settings_t *settings);
#endif
