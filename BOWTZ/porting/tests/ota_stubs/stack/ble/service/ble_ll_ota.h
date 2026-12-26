#pragma once
#include <stdint.h>
#define OTA_SUCCESS 0
#define CMD_OTA_FW_VERSION 0xff00u
#define CMD_OTA_START 0xff01u
#define CMD_OTA_END 0xff02u
extern struct host_ota_service { uint8_t ota_start_flag; } blcOta;
unsigned short crc16(unsigned char *p, int n);
typedef struct { uint32_t dma_len; uint8_t type,rf_len; uint16_t l2capLen,chanId;
    uint8_t opcode,handle,handle1,value[244]; } rf_packet_att_write_t;
extern uint32_t blt_ota_start_tick;
static inline uint16_t bls_ll_getConnectionInterval(void){return 24u;}
static inline uint16_t bls_ll_getConnectionLatency(void){return 0u;}
static inline uint16_t blc_att_getEffectiveMtuSize(uint16_t handle){(void)handle;return 247u;}
int otaWrite(void *packet);
