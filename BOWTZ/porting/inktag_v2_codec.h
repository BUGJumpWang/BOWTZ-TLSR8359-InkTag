#pragma once
#include <stddef.h>
#include <stdint.h>

/* InkTag V2 envelope. Operation-specific bodies are intentionally opaque. */
#define INKTAG_V2_HEADER_SIZE 3u
#define INKTAG_V2_OP_TRANSFER_BEGIN  0x10u
#define INKTAG_V2_OP_TRANSFER_WRITE  0x11u
#define INKTAG_V2_OP_TRANSFER_COMMIT 0x12u
#define INKTAG_V2_OP_TRANSFER_ABORT  0x13u

typedef struct {
    uint8_t opcode;
    uint8_t transaction_id;
    uint8_t flags;
    const uint8_t *body;
    uint16_t body_length;
} inktag_v2_frame_t;

int inktag_v2_decode(const uint8_t *data, uint16_t length, inktag_v2_frame_t *out);
uint16_t inktag_v2_encode(uint8_t *out, uint16_t capacity,
                          uint8_t opcode, uint8_t transaction_id, uint8_t flags,
                          const uint8_t *body, uint16_t body_length);
uint32_t inktag_crc32(const uint8_t *data, size_t length);
