#pragma once
#include <stdint.h>

#define BATTERY_READING_VOLTAGE_VALID 0x01u
#define BATTERY_READING_TEMPERATURE_VALID 0x02u
#define BATTERY_PERCENT_UNKNOWN 0xffu
#define BATTERY_TEMPERATURE_UNKNOWN (-32768)
#define BATTERY_SAMPLE_INTERVAL_SECONDS 300u
#define BATTERY_RETRY_INTERVAL_SECONDS 30u

#ifndef BOWTZ_ADC_VREF_MV
#define BOWTZ_ADC_VREF_MV 1175u
#endif
#ifndef BOWTZ_TEMPERATURE_OFFSET_CENTI_C
#define BOWTZ_TEMPERATURE_OFFSET_CENTI_C 0
#endif

typedef struct {
    uint16_t voltage_mv;
    int16_t temperature_centi_c;
    uint8_t percent;
    uint8_t valid;
} battery_reading_t;

void battery_init(void);
uint8_t battery_poll(uint32_t now_seconds);
const battery_reading_t *battery_get_reading(void);
uint16_t get_battery_mv(void);
uint8_t get_battery_level(uint16_t battery_mv);
int16_t get_temperature_c(void); /* signed whole degrees, -32768 if invalid */
uint16_t battery_voltage_from_adc(uint16_t code, uint16_t vref_mv);
int16_t battery_temperature_from_adc(uint16_t code, uint16_t vref_mv);
void battery_set_temperature_offset_centi_c(int16_t offset_centi_c);
