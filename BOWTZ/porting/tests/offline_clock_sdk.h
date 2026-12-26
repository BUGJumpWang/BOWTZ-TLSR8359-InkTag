#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#define RAM
#define _attribute_ram_code_
#define CLOCK_16M_SYS_TIMER_CLK_1S 16000000u
#define CLOCK_16M_SYS_TIMER_CLK_1MS 16000u
#define CLOCK_SYS_CLOCK_1S 24000000u
#define BOWTZ_CONN_MIN 12u
#define BOWTZ_CONN_MAX 24u
#define BOWTZ_CONN_TIMEOUT 400u
#define BLE_SUCCESS 0u
#define blc_att_getEffectiveMtuSize(handle) 250u
#define EPD_BLE_CMD_OUT_DP_H 30u
#define SUSPEND_DISABLE 0u
#define SUSPEND_ADV 1u
#define SUSPEND_CONN 2u
#define DEEPSLEEP_RETENTION_ADV 4u
#define DEEPSLEEP_RETENTION_CONN 8u
#define AS_GPIO 1u
#define PM_PIN_PULLUP_1M 1u
#define PM_PIN_PULLDOWN_100K 2u
#define RF_POWER_P3p01dBm 0u
enum { GPIO_PA1, GPIO_PB1, GPIO_PB4, GPIO_PC4, GPIO_PC5, GPIO_PC6, PIN_COUNT };
typedef struct { uint16_t l2capLen; uint8_t value, tail[246]; } rf_packet_att_write_t;
uint32_t clock_time(void);
#define clock_time_exceed(ref,us) ((uint32_t)(clock_time()-(ref))>(us)*16u)
void gpio_write(unsigned pin, unsigned value);
void gpio_set_output_en(unsigned pin, unsigned on);
void gpio_set_input_en(unsigned pin, unsigned on);
int gpio_is_output_en(unsigned pin);
int gpio_read(unsigned pin);
#define gpio_shutdown(pin) gpio_set_output_en(pin,0)
#define gpio_set_func(pin,func) ((void)0)
#define gpio_setup_up_down_resistor(pin,pull) ((void)0)
#define WaitMs(ms) ((void)0)
#define WaitUs(us) ((void)0)
#define rf_set_power_level_index(power) ((void)0)
#define blc_ll_initBasicMCU() ((void)0)
#define blc_ll_recoverDeepRetention() ((void)0)
#define blt_sdk_main_loop() ((void)0)
#define random_generator_init() ((void)0)
#define bls_ll_getConnectionInterval() 12u
#define bls_ll_getConnectionLatency() 0u
#define bls_l2cap_requestConnParamUpdate(a,b,c,d) ((void)0)
void bls_pm_setSuspendMask(unsigned mask);
unsigned bls_att_pushNotifyData(uint16_t handle, uint8_t *data, int length);
