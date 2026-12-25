#ifndef WZBZ_COMPAT_H
#define WZBZ_COMPAT_H
#include <stdint.h>
extern uint8_t wzbz_compat_ccc[2];
void wzbz_compat_init(void);
int wzbz_compat_write(void *packet);
uint8_t wzbz_compat_active(void);
uint8_t wzbz_compat_scene(void);
void wzbz_compat_process(uint32_t now, uint8_t connected);
void wzbz_compat_deactivate(void);
#endif
