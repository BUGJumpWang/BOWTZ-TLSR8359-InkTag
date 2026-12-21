#pragma once
#include <stdint.h>

typedef struct {
    uint16_t year;
    uint8_t month, day, weekday, iso_week;
    uint16_t lunar_year;
    uint8_t lunar_month, lunar_day, lunar_leap, lunar_valid;
} ref_date_t;

void ref_date_from_days(uint32_t days, ref_date_t *date);
uint32_t ref_date_days(uint16_t year, uint8_t month, uint8_t day);
uint8_t ref_month_days(uint16_t year, uint8_t month);
void ref_lunar_text(const ref_date_t *date, char *text);
void ref_lunar_day_text(const ref_date_t *date, char *text);
void ref_lunar_year_text(const ref_date_t *date, char *text);
const char *ref_day_label(uint32_t days, const ref_date_t *date, uint8_t *accent);
const char *ref_next_term(uint32_t days, uint16_t *remaining);
/* 0=ordinary, 1=official rest, 2=official work. Only published 2026 overrides. */
uint8_t ref_day_policy(const ref_date_t *date);
