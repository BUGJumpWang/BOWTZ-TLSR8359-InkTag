#include <stdint.h>
#include "tl_common.h"
#include "app_config.h"
#include "drivers.h"
#include "battery.h"

/* PB7 is the unused GPIO selected by the original SDK battery backend.
 * Driving this ADC pad high measures the MCU supply, without an external
 * resistor divider. It is not a measurement upstream of a board regulator.
 */
#define BATTERY_ADC_PIN GPIO_PB7
#define ADC_SAMPLE_COUNT 8u
#define ADC_TIMEOUT_US 500u

static RAM battery_reading_t reading = {0u, BATTERY_TEMPERATURE_UNKNOWN, BATTERY_PERCENT_UNKNOWN, 0u};
static RAM uint32_t last_sample_seconds = 0u;
static RAM uint8_t sample_attempted = 0u;
static RAM int16_t runtime_temperature_offset_centi_c = 0;

uint16_t battery_voltage_from_adc(uint16_t code, uint16_t vref_mv)
{
    uint32_t mv;
    if (!code || code >= 0x1fffu || vref_mv < 1000u || vref_mv > 1400u) return 0u;
    /* 14-bit differential ADC: 13 magnitude bits, 1/8 prescaler. */
    mv = ((uint32_t)code * vref_mv + 512u) / 1024u;
    return (mv >= 1800u && mv <= 3600u) ? (uint16_t)mv : 0u;
}

int16_t battery_temperature_from_adc(uint16_t code, uint16_t vref_mv)
{
    int32_t delta_uv, numerator, centi;
    if (!code || code >= 0x1fffu || vref_mv < 1000u || vref_mv > 1400u)
        return BATTERY_TEMPERATURE_UNKNOWN;
    /* TLSR8359 datasheet section 12: delta_V = 130mV +
     * 0.51mV/C * (T + 40C). Temperature uses prescaler 1, not 1/8.
     * The reduced fraction below avoids 64-bit arithmetic and overflow.
     */
    delta_uv = (int32_t)(((uint32_t)code * vref_mv * 125u + 512u) / 1024u);
    numerator = (delta_uv - 130000) * 100;
    centi = (numerator >= 0 ? numerator + 255 : numerator - 255) / 510 - 4000;
    centi += BOWTZ_TEMPERATURE_OFFSET_CENTI_C + runtime_temperature_offset_centi_c;
    if (centi < -4000 || centi > 8500) return BATTERY_TEMPERATURE_UNKNOWN;
    return (int16_t)centi;
}

uint8_t get_battery_level(uint16_t mv)
{
    /* Coarse 3V primary-cell estimate, preserving the original 2.2..3.1V
     * endpoints. This is voltage-based, not a coulomb-counted capacity.
     */
    if (mv <= 2200u) return 0u;
    if (mv >= 3100u) return 100u;
    return (uint8_t)(((uint32_t)(mv - 2200u) * 100u + 450u) / 900u);
}

static uint8_t adc_read_code(uint16_t *result)
{
    volatile uint32_t dma[ADC_SAMPLE_COUNT] __attribute__((aligned(16)));
    uint16_t values[ADC_SAMPLE_COUNT], value;
    uint32_t start;
    unsigned i, j;
    uint8_t ok = 1u;

    for (i = 0u; i < ADC_SAMPLE_COUNT; ++i) dma[i] = 0u;
    adc_reset_adc_module();
    adc_power_on_sar_adc(1);
    WaitUs(200);
    adc_config_misc_channel_buf((uint16_t *)dma, sizeof(dma));
    start = clock_time();
    dfifo_enable_dfifo2();
    for (i = 0u; i < ADC_SAMPLE_COUNT; ++i) {
        while (!dma[i] && !clock_time_exceed(start, ADC_TIMEOUT_US)) {}
        value = (uint16_t)dma[i];
        if (!value || (value & 0x2000u) || (value & 0x1fffu) == 0x1fffu) {ok = 0u; break;}
        value &= 0x1fffu;
        for (j = i; j > 0u && values[j - 1u] > value; --j) values[j] = values[j - 1u];
        values[j] = value;
    }
    dfifo_disable_dfifo2();
    adc_power_on_sar_adc(0);
    adc_enable_clk_24m_to_sar_adc(0);
    if (ok) *result = (uint16_t)((values[2] + values[3] + values[4] + values[5] + 2u) / 4u);
    return ok;
}

static uint16_t sample_voltage(void)
{
    uint16_t code = 0u;
    uint8_t ok, bit = (uint8_t)BATTERY_ADC_PIN;
    uint8_t func = reg_gpio_func(BATTERY_ADC_PIN) & bit;
    uint8_t output = reg_gpio_out(BATTERY_ADC_PIN) & bit;
    uint8_t disabled = reg_gpio_oen(BATTERY_ADC_PIN) & bit;
    uint8_t input = analog_read(areg_gpio_pb_ie) & bit;
    adc_init();
    adc_vbat_init(BATTERY_ADC_PIN);
    ok = adc_read_code(&code);
    /* Restore only PB7 bits; IRQs may legitimately change other pins. */
    reg_gpio_oen(BATTERY_ADC_PIN) |= bit;
    reg_gpio_out(BATTERY_ADC_PIN) = (reg_gpio_out(BATTERY_ADC_PIN) & (uint8_t)~bit) | output;
    reg_gpio_func(BATTERY_ADC_PIN) = (reg_gpio_func(BATTERY_ADC_PIN) & (uint8_t)~bit) | func;
    gpio_set_input_en(BATTERY_ADC_PIN, input != 0u);
    reg_gpio_oen(BATTERY_ADC_PIN) = (reg_gpio_oen(BATTERY_ADC_PIN) & (uint8_t)~bit) | disabled;
    return ok ? battery_voltage_from_adc(code, BOWTZ_ADC_VREF_MV) : 0u;
}

static int16_t sample_temperature(void)
{
    uint16_t code = 0u;
    uint8_t ok;
    adc_init();
    analog_write(0x07, analog_read(0x07) & (uint8_t)~BIT(4));
    adc_set_chn_enable_and_max_state_cnt(ADC_MISC_CHN, 2);
    adc_set_state_length(240, 0, 10);
    adc_set_vref_vbat_divider(ADC_VBAT_DIVIDER_OFF);
    adc_set_ain_channel_differential_mode(ADC_MISC_CHN, TEMSENSORP, TEMSENSORN);
    adc_set_ref_voltage(ADC_MISC_CHN, ADC_VREF_1P2V);
    adc_set_resolution(ADC_MISC_CHN, RES14);
    adc_set_tsample_cycle(ADC_MISC_CHN, SAMPLING_CYCLES_6);
    adc_set_ain_pre_scaler(ADC_PRESCALER_1);
    adc_set_mode(ADC_NORMAL_MODE);
    WaitUs(200);
    ok = adc_read_code(&code);
    analog_write(0x07, analog_read(0x07) | BIT(4));
    return ok ? battery_temperature_from_adc(code, BOWTZ_ADC_VREF_MV) : BATTERY_TEMPERATURE_UNKNOWN;
}

void battery_init(void)
{
    reading.voltage_mv = 0u;
    reading.temperature_centi_c = BATTERY_TEMPERATURE_UNKNOWN;
    reading.percent = BATTERY_PERCENT_UNKNOWN;
    reading.valid = 0u;
    sample_attempted = 0u;
}

uint8_t battery_poll(uint32_t now)
{
    uint32_t interval = reading.valid == (BATTERY_READING_VOLTAGE_VALID | BATTERY_READING_TEMPERATURE_VALID) ?
        BATTERY_SAMPLE_INTERVAL_SECONDS : BATTERY_RETRY_INTERVAL_SECONDS;
    if (sample_attempted && (uint32_t)(now - last_sample_seconds) < interval) return 0u;
    sample_attempted = 1u;
    last_sample_seconds = now;
    reading.voltage_mv = sample_voltage();
    reading.temperature_centi_c = sample_temperature();
    reading.valid = 0u;
    reading.percent = BATTERY_PERCENT_UNKNOWN;
    if (reading.voltage_mv) {
        reading.valid |= BATTERY_READING_VOLTAGE_VALID;
        reading.percent = get_battery_level(reading.voltage_mv);
    }
    if (reading.temperature_centi_c != BATTERY_TEMPERATURE_UNKNOWN)
        reading.valid |= BATTERY_READING_TEMPERATURE_VALID;
    return 1u;
}

void battery_set_temperature_offset_centi_c(int16_t offset_centi_c)
{
    if (offset_centi_c < -20000) offset_centi_c = -20000;
    if (offset_centi_c > 20000) offset_centi_c = 20000;
    runtime_temperature_offset_centi_c = offset_centi_c;
}

const battery_reading_t *battery_get_reading(void) {return &reading;}
uint16_t get_battery_mv(void) {return reading.voltage_mv;}
int16_t get_temperature_c(void)
{
    int16_t c = reading.temperature_centi_c;
    return c == BATTERY_TEMPERATURE_UNKNOWN ? BATTERY_TEMPERATURE_UNKNOWN :
        (int16_t)((c >= 0 ? c + 50 : c - 50) / 100);
}
