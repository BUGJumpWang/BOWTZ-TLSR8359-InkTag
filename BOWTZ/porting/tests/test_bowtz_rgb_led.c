#include "bowtz_rgb_led.h"
#include "bowtz_led_pins.h"
#include "drivers/8258/gpio_8258.h"
#include <assert.h>
#include <stdio.h>

static unsigned int levels[5];
static unsigned int output_enabled[5];
static unsigned int input_enabled[5];
static unsigned int function[5];
static unsigned int pull_config[5];

void gpio_setup_up_down_resistor(GPIO_PinTypeDef pin, GPIO_PullTypeDef pull) { pull_config[(unsigned int)pin] = (unsigned int)pull; }
void gpio_write(GPIO_PinTypeDef pin, unsigned int value) { levels[(unsigned int)pin] = value; }
void gpio_set_func(GPIO_PinTypeDef pin, GPIO_FuncTypeDef func) { function[(unsigned int)pin] = (unsigned int)func; }
void gpio_set_output_en(GPIO_PinTypeDef pin, unsigned int value) { output_enabled[(unsigned int)pin] = value; }
void gpio_set_input_en(GPIO_PinTypeDef pin, unsigned int value) { input_enabled[(unsigned int)pin] = value; }

static void assert_all_off(void)
{
    assert(levels[GPIO_PD2] == 1);
    assert(levels[GPIO_PD3] == 1);
    assert(levels[GPIO_PD4] == 1);
}

int main(void)
{
    bowtz_rgb_led_init();
    assert_all_off();

    assert(output_enabled[GPIO_PD2] == 1 && output_enabled[GPIO_PD3] == 1 && output_enabled[GPIO_PD4] == 1);
    assert(input_enabled[GPIO_PD2] == 0 && input_enabled[GPIO_PD3] == 0 && input_enabled[GPIO_PD4] == 0);
    assert(function[GPIO_PD2] == AS_GPIO && function[GPIO_PD3] == AS_GPIO && function[GPIO_PD4] == AS_GPIO);
    assert(pull_config[GPIO_PD2] == PM_PIN_PULLUP_1M);
    assert(pull_config[GPIO_PD3] == PM_PIN_PULLUP_1M);
    assert(pull_config[GPIO_PD4] == PM_PIN_PULLUP_1M);

    /* App V2 semantic RED (0x01) must sink PD3 only. */
    bowtz_rgb_led_set_channels(BOWTZ_RGB_RED_MASK);
    assert(levels[GPIO_PD3] == 0);
    assert(levels[GPIO_PD2] == 1 && levels[GPIO_PD4] == 1);

    /* App V2 semantic GREEN (0x02) must sink PD4 only. */
    bowtz_rgb_led_set_channels(BOWTZ_RGB_GREEN_MASK);
    assert(levels[GPIO_PD4] == 0);
    assert(levels[GPIO_PD2] == 1 && levels[GPIO_PD3] == 1);

    /* App V2 semantic BLUE (0x04) must sink PD2 only. */
    bowtz_rgb_led_set_channels(BOWTZ_RGB_BLUE_MASK);
    assert(levels[GPIO_PD2] == 0);
    assert(levels[GPIO_PD3] == 1 && levels[GPIO_PD4] == 1);

    /* Mixed colors and white still drive the expected channels together. */
    bowtz_rgb_led_set_channels(BOWTZ_RGB_RED_MASK | BOWTZ_RGB_BLUE_MASK);
    assert(levels[GPIO_PD3] == 0 && levels[GPIO_PD2] == 0 && levels[GPIO_PD4] == 1);
    bowtz_rgb_led_set_channels(BOWTZ_RGB_ALL_MASK);
    assert(levels[GPIO_PD2] == 0 && levels[GPIO_PD3] == 0 && levels[GPIO_PD4] == 0);

    bowtz_rgb_led_all_off();
    assert_all_off();
    puts("BOWTZ RGB LED semantic color mapping tests: PASS");
    return 0;
}
