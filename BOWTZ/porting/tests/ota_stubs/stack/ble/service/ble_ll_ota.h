#pragma once
#include <stdint.h>
#define OTA_SUCCESS 0
#define CMD_OTA_FW_VERSION 0xff00u
#define CMD_OTA_START 0xff01u
#define CMD_OTA_END 0xff02u
extern struct host_ota_service { uint8_t ota_start_flag; } blcOta;
unsigned short crc16(unsigned char *p, int n);
typedef struct { uint16_t l2capLen; uint8_t value[20]; } rf_packet_att_write_t;
int otaWrite(void *packet);
