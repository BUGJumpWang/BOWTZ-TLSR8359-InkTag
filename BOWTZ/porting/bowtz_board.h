#pragma once

#include <stdint.h>

#define BOWTZ_BOARD_IO_PIN_CONFIG 0x02u
#define BOWTZ_BOARD_IO_AUX_CONFIG 0x03u
#define BOWTZ_BOARD_PIN_RECORD_SIZE 16u
#define BOWTZ_BOARD_IO_RESPONSE_SIZE 36u
#define BOWTZ_BOARD_AUX_RESPONSE_SIZE 12u
#define BOWTZ_BOARD_PIN_NONE 255u

/* InkTag TLSR8359 pin numbers are port*8 + bit, not SDK GPIO enums.
 * role, protocol number, SDK enum, legacy EPD macro. Only the verified
 * always-powered 400x300 B/W/R electrical/driver profile is supported. */
#define BOWTZ_BOARD_PANEL_PINS(X) \
    X(MOSI,   1u, GPIO_PA1, EPD_MOSI) \
    X(CLOCK,  9u, GPIO_PB1, EPD_CLK) \
    X(CS,    12u, GPIO_PB4, EPD_CS) \
    X(DC,    20u, GPIO_PC4, EPD_DC) \
    X(RESET, 21u, GPIO_PC5, EPD_RESET) \
    X(BUSY,  22u, GPIO_PC6, EPD_BUSY)

/* Only measured common-anode LED sinks; never use a raw user GPIO number
 * as an SDK pin. The order is the default semantic RGB order. */
#define BOWTZ_BOARD_LED_PINS(X) \
    X(RED,   27u, GPIO_PD3) \
    X(GREEN, 28u, GPIO_PD4) \
    X(BLUE,  26u, GPIO_PD2)

enum bowtz_board_pin_role {
#define BOWTZ_BOARD_PANEL_ROLE(role, number, sdk, legacy) BOWTZ_BOARD_##role,
    BOWTZ_BOARD_PANEL_PINS(BOWTZ_BOARD_PANEL_ROLE)
#undef BOWTZ_BOARD_PANEL_ROLE
    BOWTZ_BOARD_ENABLE,
#define BOWTZ_BOARD_LED_ROLE(role, number, sdk) BOWTZ_BOARD_##role,
    BOWTZ_BOARD_LED_PINS(BOWTZ_BOARD_LED_ROLE)
#undef BOWTZ_BOARD_LED_ROLE
    BOWTZ_BOARD_TXD,
    BOWTZ_BOARD_RXD,
    BOWTZ_BOARD_ROLE_COUNT
};

/* Native InkTag V2 status byte values, independent of adapter/framing. */
enum bowtz_board_io_status {
    BOWTZ_BOARD_IO_OK = 0x00,
    BOWTZ_BOARD_IO_UNSUPPORTED = 0x02,
    BOWTZ_BOARD_IO_INVALID_REQUEST = 0x03,
    BOWTZ_BOARD_IO_PERSISTENCE_ERROR = 0x0c,
    BOWTZ_BOARD_IO_DENIED = 0x0d
};

/* Pass the payload after the opcode/transaction header. On OK, GET writes
 * response_len bytes; allocate BOWTZ_BOARD_IO_RESPONSE_SIZE bytes. */
uint8_t bowtz_board_get_io_config(const uint8_t *request, uint16_t request_len,
                                 uint8_t response[BOWTZ_BOARD_IO_RESPONSE_SIZE],
                                 uint16_t *response_len);
/* Persist only validated, allowlisted LED changes, never the screen socket. */
uint8_t bowtz_board_set_io_config(const uint8_t *request, uint16_t request_len);

#ifndef BOWTZ_BOARD_RUNTIME_LED_PINS
#define BOWTZ_BOARD_RUNTIME_LED_PINS 1
#endif
#if BOWTZ_BOARD_RUNTIME_LED_PINS
/* Cold boot only, before LED initialization. */
void bowtz_board_init(void);
uint8_t bowtz_board_led_pin(enum bowtz_board_pin_role role);
#else
static inline void bowtz_board_init(void) {}
#endif
