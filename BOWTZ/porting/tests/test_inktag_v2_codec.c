#include "inktag_v2_codec.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static const uint8_t sample[] = {0x10, 0x5A, 0x01, 0x11, 0x22, 0x33};
    static const uint8_t crc_text[] = "123456789";
    uint8_t encoded[16];
    inktag_v2_frame_t frame;
    uint16_t n;

    assert(inktag_v2_decode(sample, sizeof(sample), &frame) == 1);
    assert(frame.opcode == 0x10 && frame.transaction_id == 0x5A && frame.flags == 1);
    assert(frame.body_length == 3 && memcmp(frame.body, sample + 3, 3) == 0);
    assert(inktag_v2_decode(sample, 2, &frame) == 0);
    assert(inktag_v2_decode(0, sizeof(sample), &frame) == 0);
    assert(inktag_v2_decode(sample, sizeof(sample), 0) == 0);

    n = inktag_v2_encode(encoded, sizeof(encoded), 0x11, 0x7E, 0, sample + 3, 3);
    assert(n == 6);
    assert(encoded[0] == 0x11 && encoded[1] == 0x7E && encoded[2] == 0);
    assert(memcmp(encoded + 3, sample + 3, 3) == 0);
    assert(inktag_v2_encode(encoded, 5, 0x11, 0, 0, sample, 3) == 0);
    assert(inktag_v2_encode(encoded, sizeof(encoded), 0x11, 0, 0, 0, 1) == 0);
    assert(inktag_crc32(crc_text, 9) == 0xCBF43926u);
    assert(inktag_crc32(0, 0) == 0u);
    puts("InkTag V2 codec tests: PASS");
    return 0;
}
