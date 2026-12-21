#include "inktag_v2_codec.h"

int inktag_v2_decode(const uint8_t *data, uint16_t length, inktag_v2_frame_t *out)
{
    if (data == 0 || out == 0 || length < INKTAG_V2_HEADER_SIZE) return 0;
    out->opcode = data[0];
    out->transaction_id = data[1];
    out->flags = data[2];
    out->body = data + INKTAG_V2_HEADER_SIZE;
    out->body_length = (uint16_t)(length - INKTAG_V2_HEADER_SIZE);
    return 1;
}

uint16_t inktag_v2_encode(uint8_t *out, uint16_t capacity,
                          uint8_t opcode, uint8_t transaction_id, uint8_t flags,
                          const uint8_t *body, uint16_t body_length)
{
    uint32_t total = (uint32_t)INKTAG_V2_HEADER_SIZE + (uint32_t)body_length;
    uint16_t i;
    if (out == 0 || total > capacity || total > 0xFFFFu ||
        (body_length != 0u && body == 0)) return 0;
    out[0] = opcode;
    out[1] = transaction_id;
    out[2] = flags;
    for (i = 0; i < body_length; ++i) out[INKTAG_V2_HEADER_SIZE + i] = body[i];
    return (uint16_t)total;
}

uint32_t inktag_crc32(const uint8_t *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    unsigned bit;
    if (data == 0 && length != 0u) return 0u;
    for (i = 0; i < length; ++i) {
        crc ^= data[i];
        for (bit = 0; bit < 8u; ++bit) {
            uint32_t lsb = crc & 1u;
            crc >>= 1;
            if (lsb) crc ^= 0xEDB88320u;
        }
    }
    return crc ^ 0xFFFFFFFFu;
}
