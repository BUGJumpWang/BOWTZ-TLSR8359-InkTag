#include "inktag_gallery.h"

#include <assert.h>
#include <string.h>

#define BASE 0x30000ul
#define END 0x40000ul
#define SLOT_BYTES 0x8000ul
#define HEADER_BYTES 96ul
#define PLANE 15000u
#define BYTES (2u * PLANE)
#define RAW_CRC 0xf99fddf1u
#define RLE_CRC 0xfb46b101u

static uint8_t flash[END - BASE];
static unsigned touches, writes, erases;

#if TEST_ENABLE
static const uint8_t profile[] = {
    1u, 0x24u, 0u, 2u, 0u, 0x90u, 1u, 0x2cu, 1u,
    0u, 0u, 0u, 0u, 0x90u, 1u, 0x2cu, 1u
};
static uint8_t raw[BYTES], rle[BYTES], plane[PLANE];
static uint8_t frame[247], response[244], slots_rendered[12];
static uint16_t response_budget = sizeof(response);
static unsigned render_count;
#endif

void flash_read_mid(uint8_t *id)
{
    ++touches;
    id[0] = 0xc8u;
    id[1] = 0x60u;
    id[2] = 0x13u;
}

static void range(unsigned long addr, unsigned long len)
{
    assert(addr >= BASE && addr < END && len && len <= END - addr);
}

void flash_read_page(unsigned long addr, unsigned long len, uint8_t *dst)
{
    ++touches;
    range(addr, len);
    memcpy(dst, flash + addr - BASE, len);
}

void flash_write_page(unsigned long addr, unsigned long len, uint8_t *src)
{
    unsigned long i;
    ++touches;
    ++writes;
    range(addr, len);
    assert(len <= 256u - addr % 256u);
    for (i = 0u; i < len; ++i) {
        uint8_t *byte = flash + addr - BASE + i;
        assert((*byte & src[i]) == src[i]);
        *byte &= src[i];
    }
}

void flash_erase_sector(unsigned long addr)
{
    ++touches;
    ++erases;
    range(addr, 4096u);
    assert(addr % 4096u == 0u);
    memset(flash + addr - BASE, 255, 4096u);
}

#if TEST_ENABLE
static inktag_status_v2_t start_display(void *context, uint8_t slot)
{
    unsigned segment;
    const uint8_t *expected = slot ? rle : raw;
    assert(context == slots_rendered);
    assert(render_count < sizeof(slots_rendered));
    slots_rendered[render_count++] = slot;
    for (segment = 0u; segment < 2u; ++segment) {
        assert(inktag_gallery_read_plane(slot, (uint8_t)segment, plane, sizeof(plane)) ==
               INKTAG_STATUS_OK);
        assert(memcmp(plane, expected + segment * PLANE, PLANE) == 0);
    }
    return INKTAG_STATUS_OK;
}

static inktag_gallery_context_t context = {
    .screen_profile = profile, .max_write_chunk = 237u,
    .created_unix = 1786582000u, .render_context = slots_rendered,
    .render = start_display
};
static inktag_gallery_reply_t reply;

static inktag_status_v2_t request(uint8_t opcode, uint8_t tx, uint16_t length)
{
    inktag_protocol_request_t parsed;
    inktag_status_v2_t status;
    frame[0] = opcode;
    frame[1] = tx;
    frame[2] = 0x10u;
    assert(inktag_protocol_parse_request(frame, (uint16_t)(3u + length), &parsed) ==
           INKTAG_STATUS_OK);
    memset(response, 0xaau, sizeof(response));
    status = inktag_gallery_command(&context, &parsed, response, response_budget, &reply);
    if (status != INKTAG_STATUS_OK) assert(reply.length == 0u && !reply.display_started);
    return status;
}

static uint16_t descriptor(bool compressed, uint8_t content_type, uint32_t crc,
                           int selected_slot, const char *name)
{
    uint8_t *p = frame + 3u;
    uint8_t name_len = (uint8_t)strlen(name);
    p[0] = 2u;
    p[1] = 2u;
    p[2] = 2u;
    p[3] = compressed ? 0x81u : 1u;
    inktag_write_u32_le(p + 4u, BYTES);
    inktag_write_u32_le(p + 8u, crc);
    inktag_write_u32_le(p + 12u, PLANE);
    inktag_write_u32_le(p + 16u, PLANE);
    p[20] = content_type;
    memcpy(p + 21u, profile, sizeof(profile));
    p[38] = name_len;
    memcpy(p + 39u, name, name_len);
    if (selected_slot >= 0) p[39u + name_len++] = (uint8_t)selected_slot;
    return (uint16_t)(39u + name_len);
}

static void check_info(uint16_t saved, uint16_t compatible, uint16_t playable,
                       uint16_t packed_fit, uint32_t playing_interval)
{
    assert(request(0x18u, 1u, 0u) == INKTAG_STATUS_OK);
    assert(reply.length == 34u);
    assert(response[0] == 1u && inktag_read_u16_le(response + 1u) == 400u &&
           inktag_read_u16_le(response + 3u) == 300u);
    assert(inktag_read_u32_le(response + 5u) == BYTES);
    assert(inktag_read_u16_le(response + 9u) == 8u);
    assert(inktag_read_u16_le(response + 11u) == 16u);
    assert(inktag_read_u16_le(response + 13u) == packed_fit * 8u);
    assert(inktag_read_u16_le(response + 15u) == packed_fit * 8u);
    assert(inktag_read_u16_le(response + 17u) == saved);
    assert(inktag_read_u16_le(response + 19u) == compatible);
    assert(inktag_read_u16_le(response + 21u) == playable);
    assert(inktag_read_u16_le(response + 23u) == saved - compatible);
    assert(response[25] == (playing_interval != 0u));
    assert(inktag_read_u32_le(response + 26u) == playing_interval);
    assert(inktag_read_u16_le(response + 30u) == packed_fit);
    assert(inktag_read_u16_le(response + 32u) == 2u);
}

static void check_row(uint8_t after, uint8_t id, uint8_t type, const char *name)
{
    uint16_t name_len = (uint16_t)strlen(name);
    frame[3] = after;
    assert(request(0x19u, 1u, 1u) == INKTAG_STATUS_OK);
    assert(reply.length == 19u + name_len);
    assert(response[0] == 0u && response[1] == id && response[2] == type &&
           response[3] == 2u && response[4] == 2u && response[5] == 1u);
    assert(response[6] == name_len && memcmp(response + 19u, name, name_len) == 0);
    assert(memcmp(response + 7u, profile + 5u, 4u) == 0);
    assert(inktag_read_u32_le(response + 11u) == BYTES);
    assert(inktag_read_u32_le(response + 15u) == context.created_unix);
}

static void check_end(uint8_t after, uint8_t occupancy)
{
    frame[3] = after;
    assert(request(0x19u, 1u, 1u) == INKTAG_STATUS_OK && reply.length == 3u);
    assert(response[0] == 1u && response[1] == 255u && response[2] == occupancy);
}

static void check_transfer(uint8_t tx, uint32_t written)
{
    assert(request(0x14u, 12u, 0u) == INKTAG_STATUS_OK);
    assert(reply.length == 11u && response[0] == (tx != 0u));
    assert(response[1] == (tx ? 2u : 0u) && response[2] == tx);
    assert(inktag_read_u32_le(response + 3u) == written);
    assert(inktag_read_u32_le(response + 7u) == (tx ? BYTES : 0u));
}

static void upload_start(uint8_t tx, bool encoded, uint8_t type, uint32_t crc,
                         int target, uint8_t allocated, const char *name)
{
    uint16_t len = descriptor(encoded, type, crc, target, name);
    assert(request(0x10u, tx, len) == INKTAG_STATUS_OK);
    assert(inktag_gallery_upload_active());
    assert(reply.length == 5u && response[0] == 2u && response[1] == allocated);
    assert(inktag_read_u16_le(response + 2u) == 237u && response[4] == 2u);
    assert(request(0x18u, 1u, 0u) == INKTAG_STATUS_BUSY);
    check_transfer(tx, 0u);
}

static void upload_data(uint8_t tx, bool encoded)
{
    uint32_t offset = 0u;
    while (offset < BYTES) {
        uint16_t count, len;
        uint8_t *p = frame + 3u;
        inktag_write_u32_le(p, offset);
        if (!encoded) {
            uint32_t left = BYTES - offset;
            count = left > 237u ? 237u : (uint16_t)left;
            memcpy(p + 4u, raw + offset, count);
            len = (uint16_t)(4u + count);
        } else {
            uint16_t remain = (uint16_t)(PLANE - offset % PLANE);
            uint8_t value = rle[offset];
            count = remain;
            len = 6u;
            assert(remain >= 3u);
            inktag_write_u16_le(p + 4u, count);
            while (remain >= 3u) {
                uint16_t run = remain > 130u ? 130u : remain;
                if (remain - run == 1 || remain - run == 2) run -= 3u;
                p[len++] = (uint8_t)(0x80u | (run - 3u));
                p[len++] = value;
                remain = (uint16_t)(remain - run);
            }
            assert(remain == 0u && len <= 241u);
        }
        assert(request(0x11u, tx, len) == INKTAG_STATUS_OK && reply.length == 4u);
        offset += count;
        assert(inktag_read_u32_le(response) == offset);
    }
    check_transfer(tx, BYTES);
}

static void upload_commit(uint8_t tx, uint8_t allocated)
{
    assert(request(0x12u, tx, 0u) == INKTAG_STATUS_OK);
    assert(!inktag_gallery_upload_active());
    assert(reply.length == 1u && response[0] == allocated && reply.resources_changed);
    assert(!reply.display_started);
    check_transfer(0u, 0u);
}

static void check_download(uint8_t slot, const uint8_t *expected)
{
    uint32_t offset = 0u;
    uint8_t *p = frame + 3u;
    response_budget = 96u;
    while (offset < BYTES) {
        uint16_t read;
        p[0] = slot;
        inktag_write_u32_le(p + 1u, offset);
        p[5] = 232u;
        assert(request(0x1au, 1u, 6u) == INKTAG_STATUS_OK);
        assert(reply.length >= 10u && reply.length <= response_budget);
        assert(response[0] == slot && inktag_read_u32_le(response + 1u) == offset &&
               inktag_read_u32_le(response + 5u) == BYTES);
        read = (uint16_t)(reply.length - 9u);
        assert(memcmp(response + 9u, expected + offset, read) == 0);
        offset += read;
    }
    assert(offset == BYTES);
    inktag_write_u32_le(p + 1u, BYTES);
    assert(request(0x1au, 1u, 6u) == INKTAG_STATUS_INVALID_REQUEST);
    response_budget = sizeof(response);
}

static inktag_status_v2_t slide_start(uint32_t interval)
{
    frame[3] = 6u;
    inktag_write_u32_le(frame + 4u, interval);
    return request(0x09u, 5u, 5u);
}

static inktag_status_v2_t show(uint8_t slot)
{
    frame[3] = 5u;
    frame[4] = slot;
    return request(0x09u, 5u, 2u);
}

static void tests(void)
{
    uint16_t len;
    unsigned i, old_touches, old_writes, old_erases;
    uint8_t different_profile[sizeof(profile)];
    for (i = 0u; i < BYTES; ++i) raw[i] = (uint8_t)((i * 73u) ^ (i >> 7));
    memset(rle, 0xa5, PLANE);
    memset(rle + PLANE, 0x5a, PLANE);
    assert((inktag_crc32_update(UINT32_MAX, raw, BYTES) ^ UINT32_MAX) == RAW_CRC);
    assert((inktag_crc32_update(UINT32_MAX, rle, BYTES) ^ UINT32_MAX) == RLE_CRC);
    memset(flash, 0xff, sizeof(flash));
    assert(inktag_gallery_enabled() && inktag_gallery_slideshow_supported());
    assert(inktag_gallery_total_sectors() == 16u);
    check_info(0u, 0u, 0u, 2u, 0u);
    check_end(255u, 0u);
    assert(slide_start(29u) == INKTAG_STATUS_INVALID_REQUEST);
    assert(slide_start(30u) == INKTAG_STATUS_INVALID_STATE);
    assert(inktag_gallery_read_plane(0u, 0u, plane, sizeof(plane)) ==
           INKTAG_STATUS_INVALID_STATE);

    len = descriptor(false, 0u, RAW_CRC, -1, "raw");
    context.flash_blocked = true;
    old_touches = touches;
    assert(request(0x10u, 9u, len) == INKTAG_STATUS_BUSY);
    assert(request(0x18u, 1u, 0u) == INKTAG_STATUS_BUSY);
    assert(touches == old_touches);
    context.flash_blocked = false;
    context.write_blocked = true;
    assert(request(0x10u, 9u, len) == INKTAG_STATUS_LOW_POWER);
    assert(writes == 0u && erases == 0u);
    context.write_blocked = false;
    context.display_blocked = true;
    assert(request(0x10u, 9u, len) == INKTAG_STATUS_BUSY);
    context.display_blocked = false;
    response_budget = 33u;
    assert(request(0x18u, 1u, 0u) == INKTAG_STATUS_INTERNAL_ERROR);
    response_budget = sizeof(response);

    frame[3u + 21u + 5u] ^= 1u;
    assert(request(0x10u, 9u, len) == INKTAG_STATUS_INCOMPATIBLE);
    assert(writes == 0u && erases == 0u);
    upload_start(7u, true, 0u, RLE_CRC, 1, 1u, "compressed");
    assert(request(0x12u, 7u, 0u) == INKTAG_STATUS_INVALID_STATE);
    memset(frame + 3u, 0, 8u);
    frame[7u] = 5u; /* declared output length for a repeat-3 control */
    frame[9u] = 0x80u;
    old_writes = writes;
    assert(request(0x11u, 7u, 8u) == INKTAG_STATUS_INVALID_REQUEST);
    assert(writes == old_writes);
    check_transfer(7u, 0u);
    context.flash_blocked = true;
    old_touches = touches;
    assert(request(0x11u, 7u, 8u) == INKTAG_STATUS_BUSY);
    assert(request(0x12u, 7u, 0u) == INKTAG_STATUS_BUSY);
    assert(request(0x13u, 6u, 0u) == INKTAG_STATUS_INVALID_STATE);
    assert(request(0x13u, 7u, 0u) == INKTAG_STATUS_OK);
    assert(touches == old_touches);
    context.flash_blocked = false;
    check_info(0u, 0u, 0u, 2u, 0u);
    len = descriptor(false, 0u, RAW_CRC, 2, "invalid");
    old_erases = erases;
    assert(request(0x10u, 7u, len) == INKTAG_STATUS_NOT_FOUND);
    assert(erases == old_erases);
    upload_start(6u, false, 0u, RAW_CRC, -1, 0u, "battery");
    context.write_blocked = true;
    old_writes = writes;
    assert(request(0x11u, 6u, 5u) == INKTAG_STATUS_LOW_POWER);
    assert(writes == old_writes && !inktag_gallery_upload_active());
    context.write_blocked = false;

    upload_start(7u, true, 0u, RLE_CRC, 1, 1u, "compressed");
    upload_data(7u, true);
    upload_commit(7u, 1u);
    check_info(1u, 1u, 1u, 1u, 0u);
    check_row(255u, 1u, 0u, "compressed");
    check_end(1u, 2u);
    check_download(1u, rle);
    context.display_blocked = true;
    assert(show(1u) == INKTAG_STATUS_BUSY);
    context.display_blocked = false;
    assert(show(1u) == INKTAG_STATUS_OK && reply.display_started && reply.display_mode == 5u);
    assert(render_count == 1u && slots_rendered[0] == 1u);

    upload_start(8u, false, 1u, RAW_CRC ^ 1u, -1, 0u, "raw");
    upload_data(8u, false);
    assert(request(0x12u, 8u, 0u) == INKTAG_STATUS_CHECKSUM_ERROR);
    assert(!inktag_gallery_upload_active());
    check_info(1u, 1u, 1u, 1u, 0u);
    upload_start(8u, false, 1u, RAW_CRC, -1, 0u, "schedule");
    upload_data(8u, false);
    upload_commit(8u, 0u);
    check_info(2u, 2u, 1u, 0u, 0u);
    check_row(255u, 0u, 1u, "schedule");
    check_row(0u, 1u, 0u, "compressed");
    check_end(1u, 3u);
    assert(slide_start(30u) == INKTAG_STATUS_INVALID_STATE);
    len = descriptor(false, 0u, RAW_CRC, -1, "overfull");
    old_writes = writes;
    old_erases = erases;
    assert(request(0x10u, 9u, len) == INKTAG_STATUS_NO_SPACE);
    assert(writes == old_writes && erases == old_erases);
    upload_start(9u, false, 0u, RAW_CRC, 0, 0u, "raw");
    upload_data(9u, false);
    upload_commit(9u, 0u);
    check_download(0u, raw);

    context.now_seconds = UINT32_MAX - 16u;
    assert(slide_start(30u) == INKTAG_STATUS_OK && reply.display_started && reply.display_mode == 6u);
    check_info(2u, 2u, 2u, 0u, 30u);
    assert(render_count == 2u && slots_rendered[1] == 0u);
    inktag_gallery_abort_upload(); /* disconnect hook leaves playback running */
    context.now_seconds += 29u;
    old_touches = touches;
    assert(!inktag_gallery_poll(&context) && touches == old_touches);
    ++context.now_seconds;
    context.display_blocked = true;
    assert(!inktag_gallery_poll(&context));
    context.display_blocked = false;
    context.flash_blocked = true;
    old_touches = touches;
    assert(!inktag_gallery_poll(&context) && touches == old_touches);
    context.flash_blocked = false;
    assert(inktag_gallery_poll(&context));
    assert(render_count == 3u && slots_rendered[2] == 1u);
    context.now_seconds += 30u;
    assert(inktag_gallery_poll(&context));
    assert(render_count == 4u && slots_rendered[3] == 0u);
    frame[3] = 3u;
    assert(request(0x0au, 1u, 1u) == INKTAG_STATUS_OK && !reply.display_started);
    assert(!inktag_gallery_slideshow_active());
    context.now_seconds += 30u;
    assert(!inktag_gallery_poll(&context));

    memcpy(different_profile, profile, sizeof(profile));
    different_profile[1] ^= 1u;
    context.screen_profile = different_profile;
    check_info(2u, 0u, 0u, 0u, 0u);
    assert(show(1u) == INKTAG_STATUS_INCOMPATIBLE);
    context.screen_profile = profile;
    frame[3] = 1u;
    assert(request(0x1cu, 1u, 1u) == INKTAG_STATUS_OK && reply.length == 2u);
    assert(!reply.resources_changed && inktag_read_u16_le(response) == 0u);
    assert(slide_start(30u) == INKTAG_STATUS_OK);
    frame[3] = 0u;
    context.write_blocked = true;
    old_writes = writes;
    old_erases = erases;
    assert(request(0x1bu, 1u, 1u) == INKTAG_STATUS_LOW_POWER);
    assert(request(0x1cu, 1u, 1u) == INKTAG_STATUS_LOW_POWER);
    assert(writes == old_writes && erases == old_erases);
    context.write_blocked = false;
    assert(request(0x1bu, 1u, 1u) == INKTAG_STATUS_OK && reply.resources_changed);
    assert(!inktag_gallery_slideshow_active());
    check_row(255u, 1u, 0u, "compressed");
    check_end(1u, 2u);

    flash[SLOT_BYTES + HEADER_BYTES] ^= 1u;
    assert(show(1u) == INKTAG_STATUS_CHECKSUM_ERROR && render_count == 5u);
    flash[SLOT_BYTES + HEADER_BYTES] ^= 1u;
    context.screen_profile = different_profile;
    frame[3] = 1u;
    assert(request(0x1cu, 1u, 1u) == INKTAG_STATUS_OK && reply.length == 2u);
    assert(reply.resources_changed && inktag_read_u16_le(response) == 1u);
    context.screen_profile = profile;
    upload_start(8u, false, 0u, RAW_CRC, -1, 0u, "raw");
    upload_data(8u, false);
    upload_commit(8u, 0u);
    frame[3] = 0u;
    assert(request(0x1cu, 1u, 1u) == INKTAG_STATUS_OK && reply.length == 2u);
    assert(reply.resources_changed && inktag_read_u16_le(response) == 1u);
    check_end(255u, 0u);
}
#endif

int main(void)
{
#if TEST_ENABLE
    tests();
#else
    const uint8_t profile[17] = {0};
    inktag_gallery_context_t ctx = { .screen_profile = profile };
    inktag_protocol_request_t req = { .opcode = INKTAG_CMD_GET_RESOURCE_INFO };
    inktag_gallery_reply_t result;
    assert(!inktag_gallery_enabled() && !inktag_gallery_slideshow_supported());
    assert(inktag_gallery_total_sectors() == 0u && !inktag_gallery_poll(&ctx));
    assert(inktag_gallery_command(&ctx, &req, NULL, 0u, &result) ==
           INKTAG_STATUS_UNSUPPORTED);
    assert(touches == 0u);
#endif
    return 0;
}
