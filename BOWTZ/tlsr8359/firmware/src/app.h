#pragma once
#include <stdint.h>
#include "main.h"

extern uint8_t hour_refresh;
extern uint8_t minute_refresh;

void user_init_normal(void);
void user_init_deepRetn(void);
void main_loop(void);
