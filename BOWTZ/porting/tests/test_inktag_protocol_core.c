#include "inktag_protocol_core.h"
#include "inktag_protocol_v2.h"
#include "inktag_release_v1.h"
#include "inktag_packbits.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t bytes[32];
    uint16_t used;
} sink_buffer_t;

static bool collect_sink(void *context, uint8_t *decoded, uint16_t length)
{
    sink_buffer_t *sink = (sink_buffer_t *)context;
    if ((uint32_t)sink->used + length > sizeof(sink->bytes)) return false;
    memcpy(&sink->bytes[sink->used], decoded, length);
    sink->used = (uint16_t)(sink->used + length);
    return true;
}

int main(void)
{
    const uint8_t recovery_action=INKTAG_SYSTEM_ACTION_OTA_RECOVERY;
    const uint8_t reset_action=INKTAG_SYSTEM_ACTION_RESET;
    uint8_t request_packet[3] = {
        INKTAG_CMD_HELLO, 0x41u, INKTAG_RELEASE_FRAME_TAG
    };
    inktag_protocol_request_t request;
    inktag_transfer_descriptor_t descriptor;
    uint8_t transfer[20] = {0};
    uint8_t bad_transfer[20];
    uint32_t crc;
    sink_buffer_t sink = {{0}, 0};

    assert(inktag_protocol_command_mutates_persistent_state(
        INKTAG_CMD_SYSTEM_ACTION,&recovery_action,1u));
    assert(!inktag_protocol_command_mutates_persistent_state(
        INKTAG_CMD_SYSTEM_ACTION,&recovery_action,0u));
    assert(!inktag_protocol_command_mutates_persistent_state(
        INKTAG_CMD_SYSTEM_ACTION,&reset_action,1u));
    assert(inktag_protocol_parse_request(request_packet, sizeof(request_packet),
                                         &request) == INKTAG_STATUS_OK);
    assert(request.opcode == INKTAG_CMD_HELLO);
    assert(request.transaction_id == 0x41u);
    assert(request.payload_length == 0u);

    request_packet[2] = 0u;
    assert(inktag_protocol_parse_request(request_packet, sizeof(request_packet),
                                         &request) == INKTAG_STATUS_INVALID_REQUEST);
    request_packet[2] = INKTAG_RELEASE_FRAME_TAG;
    request_packet[1] = 0u;
    assert(inktag_protocol_parse_request(request_packet, sizeof(request_packet),
                                         &request) == INKTAG_STATUS_INVALID_REQUEST);
    assert(inktag_protocol_parse_request(request_packet, 2u,
                                         &request) == INKTAG_STATUS_INVALID_REQUEST);

    transfer[0] = INKTAG_TRANSFER_OBJECT_DIRECT_FRAME;
    transfer[1] = 2u; /* BWR: dual 1bpp planes */
    transfer[2] = 2u;
    transfer[3] = 0x01u; /* segment 0 is the black plane */
    inktag_write_u32_le(&transfer[4], 30000u);
    inktag_write_u32_le(&transfer[8], 0x12345678u);
    inktag_write_u32_le(&transfer[12], 15000u);
    inktag_write_u32_le(&transfer[16], 15000u);
    assert(inktag_transfer_descriptor_decode(transfer, sizeof(transfer),
                                              &descriptor) == INKTAG_STATUS_OK);
    assert(descriptor.object_type == INKTAG_TRANSFER_OBJECT_DIRECT_FRAME);
    assert(descriptor.segment_count == 2u);
    assert(descriptor.segment_size[0] == 15000u);
    assert(descriptor.segment_size[1] == 15000u);
    assert(inktag_transfer_descriptor_matches(&descriptor, 2u, 2u, 30000u));

    memcpy(bad_transfer, transfer, sizeof(transfer));
    bad_transfer[3] = 0x11u;
    assert(inktag_transfer_descriptor_decode(bad_transfer, sizeof(bad_transfer),
                                              &descriptor) == INKTAG_STATUS_INVALID_REQUEST);
    memcpy(bad_transfer, transfer, sizeof(transfer));
    inktag_write_u32_le(&bad_transfer[16], 14999u);
    assert(inktag_transfer_descriptor_decode(bad_transfer, sizeof(bad_transfer),
                                              &descriptor) == INKTAG_STATUS_INVALID_REQUEST);

    {
        static const uint8_t literal_block[] = {0x02u, 0x11u, 0x22u, 0x33u};
        static const uint8_t repeat_block[] = {0x80u, 0xA5u};
        assert(inktag_packbits_validate_block(literal_block,
                sizeof(literal_block), 3u));
        assert(inktag_packbits_stream_block(literal_block,
                sizeof(literal_block), 3u, collect_sink, &sink));
        assert(sink.used == 3u);
        assert(memcmp(sink.bytes, "\x11\x22\x33", 3u) == 0);

        sink.used = 0u;
        assert(inktag_packbits_validate_block(repeat_block,
                sizeof(repeat_block), 3u));
        assert(inktag_packbits_stream_block(repeat_block,
                sizeof(repeat_block), 3u, collect_sink, &sink));
        assert(sink.used == 3u);
        assert(sink.bytes[0] == 0xA5u && sink.bytes[1] == 0xA5u &&
               sink.bytes[2] == 0xA5u);
    }

    crc = inktag_crc32_update(0xFFFFFFFFu,
                              (const uint8_t *)"123456789", 9u) ^ 0xFFFFFFFFu;
    assert(crc == 0xCBF43926u);

    puts("Official InkTag V2 protocol core tests: PASS");
    return 0;
}
