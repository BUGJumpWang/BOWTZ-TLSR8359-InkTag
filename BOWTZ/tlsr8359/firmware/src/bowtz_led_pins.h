#pragma once
#include "drivers/8258/gpio_8258.h"
#include "bowtz_board.h"

/* BOWTZ TLSR8359F512ET32 board-specific common-anode RGB mapping.
 *
 * Package-pin tracing identifies the three sink GPIOs:
 *   TLSR package PIN31 = PD2
 *   TLSR package PIN32 = PD3
 *   TLSR package PIN1  = PD4
 *
 * The owner verified the actual LED colors with the InkTag CLI one-color
 * tests. Before this mapping correction, the protocol's RED test lit blue,
 * GREEN lit red, and BLUE lit green. Therefore the measured physical mapping
 * is PD2=BLUE, PD3=RED, PD4=GREEN.
 *
 * Keep the App V2 / CLI semantic mask order standard:
 *   bit0 (0x01) = RED, bit1 (0x02) = GREEN, bit2 (0x04) = BLUE.
 * The common anode is connected to VCC, so each channel is active-low.
 * Each cathode has its own 1 kOhm series resistor. The 100 kOhm VCC-to-PD4
 * branch is a weak external pull-up; it is not the LED current limiter.
 */
#define BOWTZ_RGB_RED_GPIO   GPIO_PD3
#define BOWTZ_RGB_GREEN_GPIO GPIO_PD4
#define BOWTZ_RGB_BLUE_GPIO  GPIO_PD2

/* The GPIOs above and the board protocol map must describe the same sinks. */

#define BOWTZ_RGB_RED_MASK   0x01u
#define BOWTZ_RGB_GREEN_MASK 0x02u
#define BOWTZ_RGB_BLUE_MASK  0x04u
#define BOWTZ_RGB_ALL_MASK 0x07u

#define BOWTZ_RGB_ACTIVE_LEVEL   0
#define BOWTZ_RGB_INACTIVE_LEVEL 1
