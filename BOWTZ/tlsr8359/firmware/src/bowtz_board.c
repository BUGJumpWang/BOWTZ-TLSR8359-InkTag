#include "bowtz_board.h"

#if BOWTZ_BOARD_RUNTIME_LED_PINS
#include "tl_common.h"
#include "app_config.h"
#include "drivers.h"
#include "flash.h"
#include "bowtz_rgb_led.h"
#endif

#define PIN_CONFIG_VERSION 1u
#define PIN_CONFIG_OVERRIDE_PRESENT 0x01u
#define PIN_CONFIG_DEFAULT_VALID 0x02u
#define PIN_CONFIG_RESTORE 0u
#define PIN_CONFIG_APPLY 1u
#define PIN_BIT(role) (1u << (role))
#define LED_POLARITY_MASK (PIN_BIT(BOWTZ_BOARD_RED) | PIN_BIT(BOWTZ_BOARD_GREEN) | PIN_BIT(BOWTZ_BOARD_BLUE))

static const uint8_t default_pins[BOWTZ_BOARD_ROLE_COUNT] = {
#define PANEL_NUMBER(role, number, sdk, legacy) number,
    BOWTZ_BOARD_PANEL_PINS(PANEL_NUMBER)
#undef PANEL_NUMBER
    BOWTZ_BOARD_PIN_NONE,
#define LED_NUMBER(role, number, sdk) number,
    BOWTZ_BOARD_LED_PINS(LED_NUMBER)
    BOWTZ_BOARD_PIN_NONE, BOWTZ_BOARD_PIN_NONE
};

#if BOWTZ_BOARD_RUNTIME_LED_PINS
static RAM uint8_t active_led_pins[] = { BOWTZ_BOARD_LED_PINS(LED_NUMBER) };
#endif
#undef LED_NUMBER

static uint8_t effective_pin(uint8_t role)
{
#if BOWTZ_BOARD_RUNTIME_LED_PINS
    if (role >= BOWTZ_BOARD_RED && role <= BOWTZ_BOARD_BLUE)
        return active_led_pins[role - BOWTZ_BOARD_RED];
#endif
    return default_pins[role];
}

static void encode_pin_record(uint8_t record[BOWTZ_BOARD_PIN_RECORD_SIZE], uint8_t effective)
{
    uint16_t active_low = 0u;
    uint8_t i;
    record[0] = PIN_CONFIG_VERSION;
    record[1] = 0u;
    for (i = 0u; i < BOWTZ_BOARD_ROLE_COUNT; ++i) {
        record[4u + i] = effective ? effective_pin(i) : default_pins[i];
        if ((LED_POLARITY_MASK & PIN_BIT(i)) && record[4u + i] != BOWTZ_BOARD_PIN_NONE)
            active_low |= PIN_BIT(i);
    }
    record[2] = (uint8_t)active_low;
    record[3] = (uint8_t)(active_low >> 8);
}

uint8_t bowtz_board_get_io_config(const uint8_t *request, uint16_t request_len,
                                 uint8_t response[BOWTZ_BOARD_IO_RESPONSE_SIZE],
                                 uint16_t *response_len)
{
    static const uint8_t no_aux_gpio[BOWTZ_BOARD_AUX_RESPONSE_SIZE] = {
        1u, 255u, 0u, 255u, 0u, 255u, 0u, 0u, 255u, 255u, 208u, 7u
    };
    uint8_t i;
    if (!response_len)
        return BOWTZ_BOARD_IO_INVALID_REQUEST;
    *response_len = 0u;
    if (!request || request_len != 1u || !response)
        return BOWTZ_BOARD_IO_INVALID_REQUEST;
    switch (request[0]) {
    case BOWTZ_BOARD_IO_PIN_CONFIG:
        response[0] = PIN_CONFIG_VERSION;
        response[1] = PIN_CONFIG_DEFAULT_VALID;
        response[2] = (uint8_t)(BOWTZ_BOARD_RUNTIME_LED_PINS?LED_POLARITY_MASK:0u);
        response[3] = (uint8_t)(BOWTZ_BOARD_RUNTIME_LED_PINS?(LED_POLARITY_MASK>>8):0u);
        encode_pin_record(&response[4], 0u);
        encode_pin_record(&response[20], 1u);
        for (i = 0u; i < BOWTZ_BOARD_PIN_RECORD_SIZE; ++i) {
            if (response[4u + i] != response[20u + i]) {
                response[1] |= PIN_CONFIG_OVERRIDE_PRESENT;
                break;
            }
        }
        *response_len = BOWTZ_BOARD_IO_RESPONSE_SIZE;
        return BOWTZ_BOARD_IO_OK;
    case BOWTZ_BOARD_IO_AUX_CONFIG:
        /* V1, three disconnected button slots, WebUI default reserved bytes. */
        for (i = 0u; i < sizeof(no_aux_gpio); ++i)
            response[i] = no_aux_gpio[i];
        *response_len = BOWTZ_BOARD_AUX_RESPONSE_SIZE;
        return BOWTZ_BOARD_IO_OK;
    default:
        return BOWTZ_BOARD_IO_UNSUPPORTED;
    }
}

static uint8_t pin_record_valid(const uint8_t *record)
{
    const uint8_t *pins = record + 4u;
    uint16_t active_low = (uint16_t)(record[2] | ((uint16_t)record[3] << 8));
    uint8_t i, j, panel_count = 0u;
    if (record[0] != PIN_CONFIG_VERSION || record[1] != 0u ||
        (active_low & ~(LED_POLARITY_MASK | PIN_BIT(BOWTZ_BOARD_ENABLE))) ||
        pins[BOWTZ_BOARD_TXD] != BOWTZ_BOARD_PIN_NONE ||
        pins[BOWTZ_BOARD_RXD] != BOWTZ_BOARD_PIN_NONE)
        return 0u;
    for (i = 0u; i < BOWTZ_BOARD_TXD; ++i) {
        if (pins[i] == BOWTZ_BOARD_PIN_NONE) {
            if (active_low & PIN_BIT(i))
                return 0u;
            continue;
        }
        if (i < BOWTZ_BOARD_ENABLE)
            ++panel_count;
        for (j = 0u; j < i; ++j) {
            if (pins[i] == pins[j])
                return 0u;
        }
    }
    return panel_count == BOWTZ_BOARD_ENABLE ||
           (panel_count == 0u && pins[BOWTZ_BOARD_ENABLE] == BOWTZ_BOARD_PIN_NONE);
}

static uint8_t validate_pin_set(const uint8_t *request, uint16_t request_len)
{
    if (!request || request_len == 0u)
        return BOWTZ_BOARD_IO_INVALID_REQUEST;
    if (request[0] != BOWTZ_BOARD_IO_PIN_CONFIG)
        return BOWTZ_BOARD_IO_UNSUPPORTED;
    if (request_len < 2u)
        return BOWTZ_BOARD_IO_INVALID_REQUEST;
    if (request[1] == PIN_CONFIG_RESTORE && request_len == 2u)
        return BOWTZ_BOARD_IO_OK;
    if (request[1] == PIN_CONFIG_APPLY && request_len == 2u + BOWTZ_BOARD_PIN_RECORD_SIZE &&
        pin_record_valid(request + 2u))
        return BOWTZ_BOARD_IO_OK;
    return BOWTZ_BOARD_IO_INVALID_REQUEST;
}

#if BOWTZ_BOARD_RUNTIME_LED_PINS
static uint8_t led_config_allowed(const uint8_t *record)
{
    const uint8_t *pins=record+4u;
    const uint16_t active_low=(uint16_t)(record[2] | ((uint16_t)record[3]<<8));
    uint8_t i,j;
    if (!pin_record_valid(record) || (active_low&PIN_BIT(BOWTZ_BOARD_ENABLE))) return 0u;
    for (i=0u;i<BOWTZ_BOARD_RED;++i) if (pins[i]!=default_pins[i]) return 0u;
    for (i=BOWTZ_BOARD_RED;i<=BOWTZ_BOARD_BLUE;++i) {
        if (pins[i]==BOWTZ_BOARD_PIN_NONE) continue;
        if (!(active_low&PIN_BIT(i))) return 0u;
        for (j=BOWTZ_BOARD_RED;j<=BOWTZ_BOARD_BLUE;++j) if (pins[i]==default_pins[j]) break;
        if (j>BOWTZ_BOARD_BLUE) return 0u;
    }
    return 1u;
}

static void select_led_pins(const uint8_t *record)
{
    uint8_t i;
    for (i=BOWTZ_BOARD_RED;i<=BOWTZ_BOARD_BLUE;++i)
        active_led_pins[i-BOWTZ_BOARD_RED]=record?record[4u+i]:default_pins[i];
}

void bowtz_board_init(void)
{
    uint8_t saved[BOWTZ_BOARD_PIN_RECORD_SIZE];
    select_led_pins(bowtz_board_record_load(saved) && led_config_allowed(saved)?saved:0);
}

uint8_t bowtz_board_led_pin(enum bowtz_board_pin_role role)
{
    if (role<BOWTZ_BOARD_RED || role>BOWTZ_BOARD_BLUE) return BOWTZ_BOARD_PIN_NONE;
    return effective_pin((uint8_t)role);
}

uint8_t bowtz_board_set_io_config(const uint8_t *request,uint16_t request_len)
{
    uint8_t factory[BOWTZ_BOARD_PIN_RECORD_SIZE],current[BOWTZ_BOARD_PIN_RECORD_SIZE];
    const uint8_t *record;
    uint8_t status=validate_pin_set(request,request_len);
    if (status!=BOWTZ_BOARD_IO_OK) return status;
    encode_pin_record(factory,0u);
    record=request[1]==PIN_CONFIG_RESTORE?factory:request+2u;
    if (!led_config_allowed(record)) return BOWTZ_BOARD_IO_DENIED;
    encode_pin_record(current,1u);
    if (!memcmp(current,record,sizeof(current))) return BOWTZ_BOARD_IO_OK;
    if (!bowtz_board_record_store(record)) return BOWTZ_BOARD_IO_PERSISTENCE_ERROR;
    select_led_pins(record);
    bowtz_rgb_led_init();
    return BOWTZ_BOARD_IO_OK;
}
#else
uint8_t bowtz_board_set_io_config(const uint8_t *request,uint16_t request_len)
{
    uint8_t status=validate_pin_set(request,request_len);
    return status==BOWTZ_BOARD_IO_OK?BOWTZ_BOARD_IO_DENIED:status;
}
#endif
