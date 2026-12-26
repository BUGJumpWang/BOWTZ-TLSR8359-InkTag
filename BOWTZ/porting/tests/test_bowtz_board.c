#include "bowtz_board.h"
#include "bowtz_led_pins.h"
#include "bowtz_rgb_led.h"
#include "inktag_protocol_v2.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t factory_record[] = {1, 0, 0x80, 0x03, 1, 9, 12, 20, 21, 22, 255, 27, 28, 26, 255, 255};
static const uint8_t aux_record[] = {1, 255, 0, 255, 0, 255, 0, 0, 255, 255, 208, 7};
static const uint8_t get_pin[] = {2};
static const uint8_t get_aux[] = {3};
static const uint8_t reset[] = {2, 0};
static uint8_t levels[5], output[5], writes;
#if BOWTZ_BOARD_RUNTIME_LED_PINS
static uint8_t flash_record[16],flash_valid,fail_save,stores;
uint8_t bowtz_board_record_load(uint8_t config[16])
{
    if (!flash_valid) return 0u;
    memcpy(config,flash_record,sizeof(flash_record));
    return 1u;
}
uint8_t bowtz_board_record_store(const uint8_t config[16])
{
    ++stores;
    if (fail_save) return 0u;
    memcpy(flash_record,config,sizeof(flash_record));flash_valid=1u;
    return 1u;
}
#endif


void gpio_setup_up_down_resistor(GPIO_PinTypeDef pin, GPIO_PullTypeDef pull)
{
    assert(pin >= GPIO_PD2 && pin <= GPIO_PD4 && pull == PM_PIN_PULLUP_1M);
}
void gpio_write(GPIO_PinTypeDef pin, unsigned int value)
{
    assert(pin >= GPIO_PD2 && pin <= GPIO_PD4 && value <= 1u);
    ++writes;
    levels[pin] = value;
}
void gpio_set_func(GPIO_PinTypeDef pin, GPIO_FuncTypeDef func)
{
    assert(pin >= GPIO_PD2 && pin <= GPIO_PD4 && func == AS_GPIO);
}
void gpio_set_output_en(GPIO_PinTypeDef pin, unsigned int value)
{
    assert(pin >= GPIO_PD2 && pin <= GPIO_PD4 && value == 1u && levels[pin] == 1u);
    output[pin] = value;
}
void gpio_set_input_en(GPIO_PinTypeDef pin, unsigned int value)
{
    assert(pin >= GPIO_PD2 && pin <= GPIO_PD4 && value == 0u);
}

static void check_levels(uint8_t pd2, uint8_t pd3, uint8_t pd4)
{
    assert(output[GPIO_PD2] && output[GPIO_PD3] && output[GPIO_PD4]);
    assert(levels[GPIO_PD2] == pd2 && levels[GPIO_PD3] == pd3 && levels[GPIO_PD4] == pd4);
}

static void check_pin_response(uint8_t flags, const uint8_t *effective)
{
    uint8_t response[BOWTZ_BOARD_IO_RESPONSE_SIZE];
    uint16_t len;
    assert(bowtz_board_get_io_config(get_pin, sizeof(get_pin), response, &len) == INKTAG_STATUS_OK);
    assert(len == 36u && response[0] == 1u && response[1] == flags);
    assert(response[2] == (BOWTZ_BOARD_RUNTIME_LED_PINS?0x80u:0u) &&
           response[3] == (BOWTZ_BOARD_RUNTIME_LED_PINS?3u:0u));
    assert(memcmp(response + 4, factory_record, sizeof(factory_record)) == 0);
    assert(memcmp(response + 20, effective, sizeof(factory_record)) == 0);
}

int main(void)
{
    uint8_t response[BOWTZ_BOARD_IO_RESPONSE_SIZE];
    uint8_t req[2 + sizeof(factory_record)] = {2, 1};
    uint8_t *record = req + 2;
    uint16_t len;
    memcpy(record, factory_record, sizeof(factory_record));
    check_pin_response(0x02, factory_record);
    memset(response, 0xcc, sizeof(response));
    assert(bowtz_board_get_io_config(get_aux, sizeof(get_aux), response, &len) == INKTAG_STATUS_OK);
    assert(len == 12u && memcmp(response, aux_record, len) == 0 && response[12] == 0xcc);
    assert(bowtz_board_get_io_config(reset, sizeof(reset), response, &len) == INKTAG_STATUS_INVALID_REQUEST && len == 0u);
    assert(bowtz_board_get_io_config((const uint8_t[]){4}, 1u, response, &len) == INKTAG_STATUS_UNSUPPORTED && len == 0u);

    assert(bowtz_board_set_io_config(get_aux, sizeof(get_aux)) == INKTAG_STATUS_UNSUPPORTED);
    assert(bowtz_board_set_io_config(reset, 1u) == INKTAG_STATUS_INVALID_REQUEST);
    assert(bowtz_board_set_io_config(reset, sizeof(reset)) == (BOWTZ_BOARD_RUNTIME_LED_PINS?INKTAG_STATUS_OK:INKTAG_STATUS_DENIED));
    assert(bowtz_board_set_io_config(req, sizeof(req) - 1u) == INKTAG_STATUS_INVALID_REQUEST);
    assert(bowtz_board_set_io_config(req, sizeof(req)) == (BOWTZ_BOARD_RUNTIME_LED_PINS?INKTAG_STATUS_OK:INKTAG_STATUS_DENIED));
    record[0] = 2;
    assert(bowtz_board_set_io_config(req, sizeof(req)) == INKTAG_STATUS_INVALID_REQUEST);
    record[0] = 1;
    record[1] = 1;
    assert(bowtz_board_set_io_config(req, sizeof(req)) == INKTAG_STATUS_INVALID_REQUEST);
    record[1] = 0;
    record[4 + BOWTZ_BOARD_TXD] = 17;
    assert(bowtz_board_set_io_config(req, sizeof(req)) == INKTAG_STATUS_INVALID_REQUEST);
    record[4 + BOWTZ_BOARD_TXD] = 255;
    record[4 + BOWTZ_BOARD_RED] = 28;
    assert(bowtz_board_set_io_config(req, sizeof(req)) == INKTAG_STATUS_INVALID_REQUEST);
    record[4 + BOWTZ_BOARD_RED] = 255;
    assert(bowtz_board_set_io_config(req, sizeof(req)) == INKTAG_STATUS_INVALID_REQUEST);
    record[4 + BOWTZ_BOARD_RED] = 27;
    record[4 + BOWTZ_BOARD_CS] = 255;
    assert(bowtz_board_set_io_config(req, sizeof(req)) == INKTAG_STATUS_INVALID_REQUEST);
    assert(writes == 0);

    bowtz_board_init();
    bowtz_rgb_led_init();
    check_levels(1, 1, 1);
    bowtz_rgb_led_set_channels(BOWTZ_RGB_RED_MASK);
    check_levels(1, 0, 1);

#if BOWTZ_BOARD_RUNTIME_LED_PINS
    memcpy(record,factory_record,sizeof(factory_record));writes=0;
    for (unsigned pin=0;pin<255;pin++) if (pin!=26 && pin!=27 && pin!=28) {
        record[4+BOWTZ_BOARD_RED]=(uint8_t)pin;
        assert(bowtz_board_set_io_config(req,sizeof(req))!=INKTAG_STATUS_OK);
    }
    record[4+BOWTZ_BOARD_RED]=27;record[2]=0;
    assert(bowtz_board_set_io_config(req,sizeof(req))==INKTAG_STATUS_DENIED);
    record[2]=0x80;record[4+BOWTZ_BOARD_MOSI]=5;
    assert(bowtz_board_set_io_config(req,sizeof(req))==INKTAG_STATUS_DENIED);
    record[4+BOWTZ_BOARD_MOSI]=1;record[4+BOWTZ_BOARD_ENABLE]=5;
    assert(bowtz_board_set_io_config(req,sizeof(req))==INKTAG_STATUS_DENIED);
    assert(writes==0 && stores==0);
    check_pin_response(0x02,factory_record);
    check_levels(1,0,1);

    record[4+BOWTZ_BOARD_ENABLE]=255;
    record[4+BOWTZ_BOARD_RED]=26;
    record[4+BOWTZ_BOARD_GREEN]=27;
    record[4+BOWTZ_BOARD_BLUE]=255;
    record[3]=1;
    fail_save=1;
    assert(bowtz_board_set_io_config(req,sizeof(req))==INKTAG_STATUS_PERSISTENCE_ERROR);
    check_pin_response(0x02,factory_record);
    check_levels(1,0,1);
    fail_save=0;
    assert(bowtz_board_set_io_config(req,sizeof(req))==INKTAG_STATUS_OK);
    assert(bowtz_board_set_io_config(req,sizeof(req))==INKTAG_STATUS_OK && stores==2);
    check_pin_response(0x03,record);
    check_levels(1,1,1);
    bowtz_rgb_led_set_channels(BOWTZ_RGB_RED_MASK);check_levels(0,1,1);
    bowtz_rgb_led_set_channels(BOWTZ_RGB_GREEN_MASK);check_levels(1,0,1);
    bowtz_rgb_led_set_channels(BOWTZ_RGB_BLUE_MASK);check_levels(1,1,1);
    bowtz_board_init();bowtz_rgb_led_init();
    check_pin_response(0x03,record);
    flash_record[4+BOWTZ_BOARD_MOSI]=5;
    bowtz_board_init();bowtz_rgb_led_init();
    check_pin_response(0x02,factory_record);
    assert(bowtz_board_set_io_config(req,sizeof(req))==INKTAG_STATUS_OK);
    assert(bowtz_board_set_io_config(reset,sizeof(reset))==INKTAG_STATUS_OK);
    bowtz_board_init();bowtz_rgb_led_init();
    check_pin_response(0x02,factory_record);
    bowtz_rgb_led_set_channels(BOWTZ_RGB_BLUE_MASK);check_levels(0,1,1);
#endif
    puts("BOWTZ board IO codec / RGB pin safety: PASS");
    return 0;
}
