#include "tl_common.h"
#include "drivers.h"
#include "drivers/8258/gpio_8258.h"
#include "bowtz_led_pins.h"
#include "bowtz_rgb_led.h"

/* Keep the WebUI map tied to the GPIOs actually driven by this module. */
#define BOWTZ_RGB_ASSERT_PIN(role, number, sdk) \
    typedef char bowtz_rgb_##role##_matches_board[(BOWTZ_RGB_##role##_GPIO == sdk) ? 1 : -1];
BOWTZ_BOARD_LED_PINS(BOWTZ_RGB_ASSERT_PIN)
#undef BOWTZ_RGB_ASSERT_PIN

static void rgb_pin_init(GPIO_PinTypeDef pin)
{
    /* Keep the common-anode cathode safely pulled inactive even during
     * reset/retention transitions, then preload HIGH before enabling output. */
    gpio_setup_up_down_resistor(pin, PM_PIN_PULLUP_1M);
    gpio_write(pin, BOWTZ_RGB_INACTIVE_LEVEL);
    gpio_set_func(pin, AS_GPIO);
    gpio_set_output_en(pin, 1);
    gpio_set_input_en(pin, 0);
}

void bowtz_rgb_led_init(void)
{
    /* Initialize all physical sinks, even if a saved map omits a channel. */
    rgb_pin_init(BOWTZ_RGB_RED_GPIO);
    rgb_pin_init(BOWTZ_RGB_GREEN_GPIO);
    rgb_pin_init(BOWTZ_RGB_BLUE_GPIO);
    bowtz_rgb_led_all_off();
}

#if BOWTZ_BOARD_RUNTIME_LED_PINS
static void rgb_mapped_write(enum bowtz_board_pin_role role, uint8_t on)
{
    uint8_t level = on ? BOWTZ_RGB_ACTIVE_LEVEL : BOWTZ_RGB_INACTIVE_LEVEL;
    switch (bowtz_board_led_pin(role)) {
#define RGB_SESSION_CASE(role, number, sdk) case number: gpio_write(sdk, level); break;
        BOWTZ_BOARD_LED_PINS(RGB_SESSION_CASE)
#undef RGB_SESSION_CASE
    default:
        break; /* disconnected or invalid, never write an arbitrary GPIO */
    }
}
#endif

void bowtz_rgb_led_set_channels(uint8_t mask)
{
    /* Protocol masks are semantic RGB bits, not physical GPIO order. */
#if BOWTZ_BOARD_RUNTIME_LED_PINS
    rgb_mapped_write(BOWTZ_BOARD_RED, mask & BOWTZ_RGB_RED_MASK);
    rgb_mapped_write(BOWTZ_BOARD_GREEN, mask & BOWTZ_RGB_GREEN_MASK);
    rgb_mapped_write(BOWTZ_BOARD_BLUE, mask & BOWTZ_RGB_BLUE_MASK);
#else
    gpio_write(BOWTZ_RGB_RED_GPIO,
        (mask & BOWTZ_RGB_RED_MASK) ? BOWTZ_RGB_ACTIVE_LEVEL : BOWTZ_RGB_INACTIVE_LEVEL);
    gpio_write(BOWTZ_RGB_GREEN_GPIO,
        (mask & BOWTZ_RGB_GREEN_MASK) ? BOWTZ_RGB_ACTIVE_LEVEL : BOWTZ_RGB_INACTIVE_LEVEL);
    gpio_write(BOWTZ_RGB_BLUE_GPIO,
        (mask & BOWTZ_RGB_BLUE_MASK) ? BOWTZ_RGB_ACTIVE_LEVEL : BOWTZ_RGB_INACTIVE_LEVEL);
#endif
}

void bowtz_rgb_led_all_off(void)
{
    bowtz_rgb_led_set_channels(0);
}
