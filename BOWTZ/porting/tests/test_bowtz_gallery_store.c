#include "bowtz_gallery_store.h"
#include <assert.h>
#include <string.h>

#define BASE 0x30000ul
#define END 0x40000ul
#define SLOT 0x8000ul
#define HEADER 96ul
#define MARKER 92ul
#define OWNER 80ul
#define TAIL_OWNER (SLOT - 12ul)
#define SECTOR 4096ul
#define PAGE 256ul
#define EXPECTED_CRC 0xf99fddf1u

#if defined(TEST_MATCH)
static uint8_t flash[END + 1ul];
static uint8_t image[BOWTZ_GALLERY_IMAGE_BYTES];
static uint8_t jedec[3];
static unsigned reads, writes, erases;
static unsigned long last_write, bad_write = END, bad_erase = END;
static unsigned long capture_start, capture_end;
static int check_slot;

static void check_range(unsigned long addr, unsigned long len)
{
    assert(addr >= BASE && addr < END && len && len <= END - addr);
    if (check_slot) assert(addr >= capture_start && addr + len <= capture_end);
}

void flash_read_mid(uint8_t *id) { memcpy(id, jedec, 3u); }

void flash_read_page(unsigned long addr, unsigned long len, uint8_t *dst)
{
    check_range(addr, len);
    assert(len <= PAGE - addr % PAGE);
    memcpy(dst, flash + addr, len);
    ++reads;
}

void flash_write_page(unsigned long addr, unsigned long len, uint8_t *src)
{
    unsigned long i, within = (addr - BASE) % SLOT;
    check_range(addr, len);
    assert(len <= PAGE - addr % PAGE);
    /* SDK requires a staged source. */
    assert((uintptr_t)src < (uintptr_t)image || (uintptr_t)src >= (uintptr_t)image + sizeof(image));
    if (within == MARKER) {
        assert(len == 4u);
        if (src[0] != 0u) {
            assert(last_write == addr - MARKER);
            assert(flash[addr] == 0xffu && flash[addr + 3u] == 0xffu);
            assert(memcmp(flash + addr - MARKER + HEADER, image, sizeof(image)) == 0);
        }
    } else if (within == OWNER || within == TAIL_OWNER) {
        assert(len == 12u);
    } else {
        assert(within == 0ul || (within >= HEADER && within + len <= HEADER + sizeof(image)));
    }
    ++writes;
    last_write = addr;
    if (addr == bad_write) len = 1; /* NOR page program torn after first byte. */
    for (i = 0; i < len; ++i) {
        assert((flash[addr + i] & src[i]) == src[i]);
        flash[addr + i] &= src[i];
    }
}

void flash_erase_sector(unsigned long addr)
{
    check_range(addr, SECTOR);
    assert(addr % SECTOR == 0);
    ++erases;
    memset(flash + addr, 0xff, addr == bad_erase ? 1u : SECTOR);
}

static void set_jedec(uint32_t id)
{
    jedec[0] = (uint8_t)(id >> 16);
    jedec[1] = (uint8_t)(id >> 8);
    jedec[2] = (uint8_t)id;
}

static void begin(uint8_t slot, uint32_t crc)
{
    unsigned prev = erases;
    capture_start = BASE + slot * SLOT;
    capture_end = capture_start + SLOT;
    check_slot = 1;
    assert(bowtz_gallery_upload_begin(slot, sizeof(image), crc));
    assert(erases == prev || erases == prev + 8u);
    check_slot = 0;
}

static void write_remaining(uint32_t off)
{
    while (off < sizeof(image)) {
        uint16_t len = sizeof(image) - off > 511u ? 511u : (uint16_t)(sizeof(image) - off);
        assert(bowtz_gallery_upload_write(off, image + off, len));
        off += len;
    }
}

static void assert_closed(uint8_t slot)
{
    uint8_t tmp;
    assert(!bowtz_gallery_open(slot, 0));
    assert(!bowtz_gallery_read(slot, 0, &tmp, 1));
}

int main(void)
{
    static uint8_t back[BOWTZ_GALLERY_IMAGE_BYTES];
    bowtz_gallery_info_t info;
    bowtz_gallery_image_t meta = {0}, reopened;
    uint8_t mismatch[40], selected;
    unsigned i, prev;
    const uint32_t expected = BOWTZ_GALLERY_EXPECTED_JEDEC;
    const uint32_t accepted = expected ? expected : 0xc86013u;
    const uint32_t rejected[] = {0u, 0xffffffu, 0xc86012u, 0xc86014u, 0xee6013u,
                                 expected && expected != 0x514013u ? 0x514013u : 0u};
    memset(flash + BASE, 0xff, END - BASE);
    for (i = 0; i < sizeof(image); ++i) image[i] = (uint8_t)((i * 73u) ^ (i >> 7));
    for (i = 0; i < sizeof(rejected) / sizeof(rejected[0]); ++i) {
        set_jedec(rejected[i]);
        assert(!bowtz_gallery_capacity() && !bowtz_gallery_count());
        assert(!bowtz_gallery_upload_begin(0, sizeof(image), EXPECTED_CRC));
        assert(!bowtz_gallery_erase(0));
        assert_closed(0);
    }
    assert(reads == 0u && writes == 0u && erases == 0u);
    set_jedec(accepted);
    flash[END - 30u] = 0x42u; /* Unowned factory data, even in slot slack. */
    assert(!bowtz_gallery_capacity() && !bowtz_gallery_count());
    assert(!bowtz_gallery_slot_usable(1));
    assert(!bowtz_gallery_erase(0) && !bowtz_gallery_erase(1));
    assert(!bowtz_gallery_upload_begin(1, sizeof(image), EXPECTED_CRC));
    assert(!erases && !writes && flash[END - 30u] == 0x42u);
    prev = reads;
    assert(!bowtz_gallery_capacity() && !bowtz_gallery_count() && reads == prev);
    flash[END - 30u] = 0xffu;
    set_jedec(0);
    assert(!bowtz_gallery_capacity());
    set_jedec(accepted);
    assert(bowtz_gallery_capacity() == 2u && !bowtz_gallery_count());
    assert(!bowtz_gallery_upload_begin(2, sizeof(image), EXPECTED_CRC));
    assert(!bowtz_gallery_upload_begin(255, sizeof(image), EXPECTED_CRC));
    assert(!bowtz_gallery_upload_begin(0, sizeof(image) - 1u, EXPECTED_CRC));
    assert(!bowtz_gallery_upload_begin(0, sizeof(image) + 1u, EXPECTED_CRC));
    assert(!bowtz_gallery_erase(2));
    assert(!erases && !writes);
    assert(bowtz_gallery_slot_usable(0) && bowtz_gallery_slot_usable(1));
    assert(!bowtz_gallery_slot_usable(2));
    assert(bowtz_gallery_erase(0) && !erases && !writes);

    begin(0, EXPECTED_CRC);
    assert(!bowtz_gallery_upload_begin(1, sizeof(image), EXPECTED_CRC));
    assert(!bowtz_gallery_erase(1));
    assert(!bowtz_gallery_upload_commit());
    assert(!bowtz_gallery_upload_write(1, image, 10));
    assert(!bowtz_gallery_upload_write(UINT32_MAX, image, 1));
    assert(!bowtz_gallery_upload_write(0, 0, 1));
    assert(!bowtz_gallery_upload_write(0, image, 0));
    assert(!bowtz_gallery_upload_write(0, image, sizeof(image) + 1u));
    assert(bowtz_gallery_upload_write(0, image, 300));
    prev = writes;
    assert(bowtz_gallery_upload_write(150, image + 150, 40));
    memcpy(mismatch, image + 150, sizeof(mismatch));
    mismatch[39] ^= 1u;
    assert(!bowtz_gallery_upload_write(150, mismatch, sizeof(mismatch)));
    assert(!bowtz_gallery_upload_write(290, image + 290, 20));
    assert(writes == prev);
    assert_closed(0);
    write_remaining(300);
    assert(!bowtz_gallery_count());
    assert(bowtz_gallery_upload_commit());
    assert(last_write == BASE + MARKER);
    set_jedec(0u); /* Clear volatile admission and read caches. */
    assert(!bowtz_gallery_capacity());
    set_jedec(accepted);
    assert(bowtz_gallery_capacity() == 2u);
    assert(!bowtz_gallery_upload_commit());
    assert(bowtz_gallery_open(0, &info) && bowtz_gallery_count() == 1u);
    assert(info.length == sizeof(image) && info.width == 400u && info.height == 300u);
    assert(info.crc32 == EXPECTED_CRC);
    prev = reads;
    assert(bowtz_gallery_read(0, 150, back, 40));
    assert(reads == prev + 2u && memcmp(back, image + 150, 40) == 0);
    assert(bowtz_gallery_read(0, 0, back, sizeof(back)) && memcmp(back, image, sizeof(back)) == 0);
    assert(!bowtz_gallery_read(0, UINT32_MAX, back, 1));
    assert(!bowtz_gallery_read(0, sizeof(image) - 1u, back, 2));
    assert(!bowtz_gallery_read(2, 0, back, 1));
    assert(!bowtz_gallery_read(0, 0, 0, 1));
    assert(bowtz_gallery_read(0, sizeof(image), 0, 0));

    begin(1, EXPECTED_CRC ^ 1u);
    write_remaining(0);
    assert(!bowtz_gallery_upload_commit());
    assert_closed(1);
    assert(bowtz_gallery_count() == 1u);

    begin(1, EXPECTED_CRC);
    assert(bowtz_gallery_upload_write(0, image, 300));
    prev = erases;
    bowtz_gallery_upload_abort();
    assert(!bowtz_gallery_upload_commit() && !bowtz_gallery_upload_write(300, image + 300, 1));
    assert(erases == prev);
    assert_closed(1);

    begin(1, EXPECTED_CRC);
    bad_write = BASE + SLOT + HEADER;
    assert(!bowtz_gallery_upload_write(0, image, 300));
    assert(!bowtz_gallery_upload_write(0, image, 300));
    assert_closed(1);

    begin(1, EXPECTED_CRC);
    bad_write = BASE + SLOT;
    write_remaining(0);
    assert(!bowtz_gallery_upload_commit());
    assert(flash[BASE + SLOT + MARKER] == 0xffu);
    assert_closed(1);

    begin(1, EXPECTED_CRC);
    bad_write = BASE + SLOT + MARKER;
    write_remaining(0);
    assert(!bowtz_gallery_upload_commit());
    assert_closed(1);
    bad_write = END;

    begin(1, EXPECTED_CRC);
    write_remaining(0);
    flash[BASE + SLOT + HEADER + 177u] ^= 1u;
    prev = writes;
    assert(!bowtz_gallery_upload_commit() && writes == prev);
    assert_closed(1);

    begin(1, EXPECTED_CRC);
    write_remaining(0);
    assert(bowtz_gallery_upload_commit());
    assert(bowtz_gallery_count() == 2u);
    flash[BASE + SLOT + 8u] ^= 1u; /* Corrupt dimensions in published header. */
    assert_closed(1);
    flash[BASE + SLOT + 8u] ^= 1u;
    assert(bowtz_gallery_open(1, 0));
    flash[BASE + SLOT + HEADER + 177u] ^= 1u;
    assert_closed(1);
    flash[BASE + SLOT + HEADER + 177u] ^= 1u;
    assert(bowtz_gallery_count() == 2u);

    bad_erase = BASE + SLOT;
    prev = erases;
    assert(!bowtz_gallery_erase(1));
    assert(erases == prev + 1u);
    assert_closed(1);
    bad_erase = END;
    assert(bowtz_gallery_slot_usable(1));
    /* Interrupt after the head ownership is re-established but before the
     * tail ownership record is complete. Only the head is now recognizable. */
    bad_write = BASE + SLOT + TAIL_OWNER;
    assert(!bowtz_gallery_erase(1));
    assert_closed(1);
    assert(bowtz_gallery_slot_usable(1));
    bad_write = END;
    assert(bowtz_gallery_erase(1));
    assert_closed(1);
    assert(bowtz_gallery_open(0, 0));
    begin(0, EXPECTED_CRC); /* Beginning replacement destroys only that slot. */
    bowtz_gallery_upload_abort();
    assert(!bowtz_gallery_count());

    assert(bowtz_gallery_store_ready() && bowtz_gallery_store_slot_count() == 2u);
    meta.size = sizeof(image);
    meta.crc = EXPECTED_CRC;
    meta.created_at = 1763101234u;
    meta.format = 2u;
    meta.segment_count = 2u;
    meta.black_mask = 1u;
    meta.content_type = INKTAG_RESOURCE_TYPE_PAGE;
    memcpy(meta.name, "BOWTZ test page", sizeof("BOWTZ test page"));
    for (i = 0; i < sizeof(meta.profile); ++i) meta.profile[i] = (uint8_t)i;
    meta.profile[5] = 0x90u;
    meta.profile[6] = 0x01u;
    meta.profile[7] = 0x2cu;
    meta.profile[8] = 0x01u;
    assert(bowtz_gallery_store_begin(2u, &meta, &selected) == INKTAG_STATUS_NOT_FOUND);
    assert(bowtz_gallery_store_begin(0u, &meta, &selected) == INKTAG_STATUS_OK);
    assert(selected == 0u);
    assert(bowtz_gallery_store_write(1, image, 20) == INKTAG_STATUS_INVALID_REQUEST);
    assert(bowtz_gallery_store_write(0, image, 20) == INKTAG_STATUS_OK);
    assert(bowtz_gallery_store_write(0, image, 20) == INKTAG_STATUS_OK);
    assert(bowtz_gallery_store_commit() == INKTAG_STATUS_INVALID_STATE);
    write_remaining(20);
    assert(bowtz_gallery_store_commit() == INKTAG_STATUS_OK);
    set_jedec(0);
    assert(!bowtz_gallery_capacity());
    set_jedec(accepted);
    assert(bowtz_gallery_store_get(0, &reopened) == INKTAG_STATUS_OK);
    assert(reopened.size == meta.size && reopened.crc == meta.crc && reopened.created_at == meta.created_at);
    assert(reopened.content_type == meta.content_type && reopened.format == meta.format);
    assert(reopened.segment_count == meta.segment_count && reopened.black_mask == meta.black_mask);
    assert(!memcmp(reopened.profile, meta.profile, sizeof(meta.profile)) && !strcmp(reopened.name, meta.name));
    flash[BASE + 20u] ^= 1u;
    assert(bowtz_gallery_store_get(0, &reopened) == INKTAG_STATUS_NOT_FOUND);
    flash[BASE + 20u] ^= 1u;
    assert(bowtz_gallery_store_verify(0) == INKTAG_STATUS_OK);
    assert(bowtz_gallery_store_read(0, 150, back, 11) == INKTAG_STATUS_OK);
    assert(!memcmp(back, image + 150u, 11u));
    assert(bowtz_gallery_store_begin(UINT8_MAX, &meta, &selected) == INKTAG_STATUS_OK);
    assert(selected == 1u);
    write_remaining(0);
    assert(bowtz_gallery_store_commit() == INKTAG_STATUS_OK);
    assert(bowtz_gallery_store_begin(UINT8_MAX, &meta, &selected) == INKTAG_STATUS_NO_SPACE);
    assert(bowtz_gallery_store_begin(0, &meta, &selected) == INKTAG_STATUS_OK);
    assert(bowtz_gallery_store_get(0, &reopened) == INKTAG_STATUS_NOT_FOUND);
    assert(bowtz_gallery_store_delete(1) == INKTAG_STATUS_BUSY);
    bowtz_gallery_store_abort();
    assert(bowtz_gallery_store_get(1, &reopened) == INKTAG_STATUS_OK);
    assert(bowtz_gallery_store_delete(1) == INKTAG_STATUS_OK);
    assert(bowtz_gallery_store_delete(1) == INKTAG_STATUS_NOT_FOUND);
    assert(flash[BASE - 1u] == 0u && flash[END] == 0u);
    return 0;
}
#else
/* This variant supplies no flash API definitions at all for the default OFF
 * build, proving the stubs link without the SDK. */
#if BOWTZ_GALLERY_STORE_ENABLE == 1
void flash_read_mid(uint8_t *id) { (void)id; assert(0); }
void flash_read_page(unsigned long a, unsigned long n, uint8_t *p)
{ (void)a; (void)n; (void)p; assert(0); }
void flash_write_page(unsigned long a, unsigned long n, uint8_t *p)
{ (void)a; (void)n; (void)p; assert(0); }
void flash_erase_sector(unsigned long a) { (void)a; assert(0); }
#endif

int main(void)
{
    uint8_t data = 0u;
    assert(!bowtz_gallery_capacity() && !bowtz_gallery_count());
    assert(!bowtz_gallery_slot_usable(0));
    assert(!bowtz_gallery_store_ready() && !bowtz_gallery_store_slot_count());
    assert(bowtz_gallery_store_get(0, 0) == INKTAG_STATUS_UNSUPPORTED);
    assert(bowtz_gallery_store_commit() == INKTAG_STATUS_UNSUPPORTED);
    assert(!bowtz_gallery_open(0, 0));
    assert(!bowtz_gallery_read(0, 0, &data, 1));
    assert(!bowtz_gallery_upload_begin(0, BOWTZ_GALLERY_IMAGE_BYTES, 0u));
    assert(!bowtz_gallery_upload_write(0, &data, 1));
    assert(!bowtz_gallery_upload_commit());
    assert(!bowtz_gallery_erase(0));
    bowtz_gallery_upload_abort();
    return 0;
}
#endif
