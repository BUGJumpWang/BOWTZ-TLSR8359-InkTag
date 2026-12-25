#pragma once
#include <stdint.h>
typedef struct {
    uint32_t dma_len;
    uint8_t type;
    uint8_t rf_len;
    uint16_t l2capLen;
    uint16_t chanId;
    uint8_t opcode;
    uint8_t handle;
    uint8_t handle1;
    uint8_t value;
    uint8_t value_tail[255];
} rf_packet_att_write_t;
uint8_t bls_att_pushNotifyData(uint16_t handle, uint8_t *data, int length);
