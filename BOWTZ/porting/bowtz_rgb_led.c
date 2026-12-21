#include "tl_common.h"
#include "drivers.h"
#include "drivers/8258/gpio_8258.h"
#include "bowtz_led_pins.h"
#include "bowtz_rgb_led.h"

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
    rgb_pin_init(BOWTZ_RGB_RED_GPIO);
    rgb_pin_init(BOWTZ_RGB_GREEN_GPIO);
    rgb_pin_init(BOWTZ_RGB_BLUE_GPIO);
    bowtz_rgb_led_all_off();
}

void bowtz_rgb_led_set_channels(uint8_t mask)
{
    /* Protocol masks are semantic RGB bits, not physical GPIO order. */
    gpio_write(BOWTZ_RGB_RED_GPIO,
        (mask & BOWTZ_RGB_RED_MASK) ? BOWTZ_RGB_ACTIVE_LEVEL : BOWTZ_RGB_INACTIVE_LEVEL);
    gpio_write(BOWTZ_RGB_GREEN_GPIO,
        (mask & BOWTZ_RGB_GREEN_MASK) ? BOWTZ_RGB_ACTIVE_LEVEL : BOWTZ_RGB_INACTIVE_LEVEL);
    gpio_write(BOWTZ_RGB_BLUE_GPIO,
        (mask & BOWTZ_RGB_BLUE_MASK) ? BOWTZ_RGB_ACTIVE_LEVEL : BOWTZ_RGB_INACTIVE_LEVEL);
}

void bowtz_rgb_led_all_off(void)
{
    bowtz_rgb_led_set_channels(0);
}
