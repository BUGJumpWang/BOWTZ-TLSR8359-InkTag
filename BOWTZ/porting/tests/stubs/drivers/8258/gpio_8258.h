#pragma once
typedef enum {
    GPIO_PD2 = 2,
    GPIO_PD3 = 3,
    GPIO_PD4 = 4
} GPIO_PinTypeDef;
typedef enum {
    AS_GPIO = 0
} GPIO_FuncTypeDef;
typedef enum {
    PM_PIN_PULLUP_1M = 1
} GPIO_PullTypeDef;
void gpio_setup_up_down_resistor(GPIO_PinTypeDef pin, GPIO_PullTypeDef pull);
void gpio_write(GPIO_PinTypeDef pin, unsigned int value);
void gpio_set_func(GPIO_PinTypeDef pin, GPIO_FuncTypeDef func);
void gpio_set_output_en(GPIO_PinTypeDef pin, unsigned int value);
void gpio_set_input_en(GPIO_PinTypeDef pin, unsigned int value);
