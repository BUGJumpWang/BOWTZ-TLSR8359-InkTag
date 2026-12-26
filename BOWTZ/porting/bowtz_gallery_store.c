#include "bowtz_gallery_store.h"

#if BOWTZ_GALLERY_STORE_ENABLE == 1
#include <string.h>
#include "drivers/8258/flash.h"
#ifdef CHIP_TYPE
#include "drivers/8258/spi_i.h"
#include "drivers/8258/irq.h"
#include "drivers/8258/timer.h"
#define GALLERY_STORE_RETENTION _attribute_data_retention_

/* tinyFlash.o does not provide the SDK's flash_read_mid(). Send the
 * read-only JESD216/RDID opcode using the same memory SPI controller.
 * Keep the entire framed transaction in RAM while mapped Flash is busy. */
_attribute_ram_code_ __attribute__((noinline)) static void gallery_read_jedec(uint8_t id[3])
{
    uint8_t i;
    const uint8_t saved_irq=irq_disable();
    mspi_high();
    sleep_us(1);
    mspi_low();
    mspi_write(0x9fu);
    mspi_wait();
    for (i=0u;i<3u;++i) id[i]=mspi_read();
    mspi_high();
    irq_restore(saved_irq);
}
#else
#define gallery_read_jedec(id) flash_read_mid(id)
#define GALLERY_STORE_RETENTION
#endif

/* Candidate gap between the 192 KiB bank A and bank B. Do not infer safety
 * from firmware binary size or density alone. End addresses are exclusive. */
#define GALLERY_BASE 0x30000ul
#define GALLERY_END 0x40000ul
#define SLOT_BYTES 0x8000ul
#define SECTOR_BYTES 0x1000ul
#define PAGE_BYTES 256u
#define HEADER_BYTES 96u
#define MARKER_OFFSET 92u
#define FLASH_BYTES_4_MBIT 0x80000ul

/* All persisted integers are little-endian. Bytes 0..68 describe the
 * image and include a metadata CRC. Bytes 80..91 store ownership, and
 * 92..95 publish the image. A second
 * ownership record in the unused slot tail protects interrupted erases. */
#define HEADER_MAGIC 0x31534742u /* BGS1 */
#define HEADER_VERSION 1u
#define HEADER_PROFILE_OFFSET 28u
#define HEADER_NAME_OFFSET (HEADER_PROFILE_OFFSET + INKTAG_STORED_IMAGE_PROFILE_BYTES)
#define HEADER_CRC_OFFSET (HEADER_NAME_OFFSET + INKTAG_STORED_IMAGE_NAME_BYTES)
#define HEADER_FIELDS_BYTES (HEADER_CRC_OFFSET + 4u)
#define OWNER_OFFSET 80u
#define PROFILE_DIMENSIONS 5u
#define GALLERY_FORMAT 2u
#define GALLERY_SEGMENTS 2u
#define GALLERY_BLACK_MASK 1u
#define GALLERY_DIMENSIONS ((uint32_t)BOWTZ_GALLERY_HEIGHT << 16 | BOWTZ_GALLERY_WIDTH)
#define OWNER_BYTES 12u
#define TAIL_OWNER_OFFSET (SLOT_BYTES - OWNER_BYTES)
#define OWNER_MAGIC 0x31574f42u /* BOW1 */
#define VALID_MARKER 0xa25c39e7u

#if GALLERY_BASE + BOWTZ_GALLERY_SLOT_COUNT * SLOT_BYTES != GALLERY_END || \
    GALLERY_END > FLASH_BYTES_4_MBIT || GALLERY_BASE % SECTOR_BYTES || \
    SLOT_BYTES % SECTOR_BYTES || SECTOR_BYTES % PAGE_BYTES || \
    HEADER_BYTES + BOWTZ_GALLERY_IMAGE_BYTES > SLOT_BYTES || \
    BOWTZ_GALLERY_PLANE_BYTES * 8u != BOWTZ_GALLERY_WIDTH * BOWTZ_GALLERY_HEIGHT || \
    MARKER_OFFSET + 4u != HEADER_BYTES || HEADER_BYTES > PAGE_BYTES || \
    HEADER_FIELDS_BYTES > OWNER_OFFSET || OWNER_OFFSET + OWNER_BYTES > MARKER_OFFSET || \
    HEADER_BYTES + BOWTZ_GALLERY_IMAGE_BYTES > TAIL_OWNER_OFFSET
#error Invalid gallery partition layout
#endif

static GALLERY_STORE_RETENTION struct {
    uint32_t written;
    bowtz_gallery_image_t image;
    uint8_t slot;
    uint8_t active;
} upload;
/* Positive verification cache for chunked reads only. Open always rescans.
 * This partition must be owned exclusively by this module at runtime. */
static GALLERY_STORE_RETENTION uint8_t verified_slots;
/* Admission stays valid while this module exclusively owns the partition;
 * remember rejection too, so main-loop probes never rescan foreign flash. */
#define GATE_UNCHECKED 0u
#define GATE_ALLOWED 1u
#define GATE_DENIED 2u
static GALLERY_STORE_RETENTION uint8_t gate;

static int supported_jedec(uint32_t id)
{
    /* 4 Mbit variants of the family IDs named by the SDK. Require the full
     * ID; some family IDs also identify distinct, smaller-density chips. */
    return id == 0xc86013u || id == 0x856013u || id == 0x514013u;
}

static int jedec_allowed(void)
{
    uint8_t id[3] = {0};
    uint32_t actual;
    const uint32_t expected = BOWTZ_GALLERY_EXPECTED_JEDEC;
    if (expected && !supported_jedec(expected)) return 0;
    gallery_read_jedec(id);
    actual = ((uint32_t)id[0] << 16) | ((uint32_t)id[1] << 8) | id[2];
    return supported_jedec(actual) && (!expected || actual == expected);
}

static unsigned long slot_base(uint8_t slot)
{
    return GALLERY_BASE + (unsigned long)slot * SLOT_BYTES;
}

static uint16_t page_chunk(unsigned long addr, uint16_t remaining)
{
    uint16_t room = (uint16_t)(PAGE_BYTES - addr % PAGE_BYTES);
    return remaining < room ? remaining : room;
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int image_valid(const bowtz_gallery_image_t *image)
{
    return image->size == BOWTZ_GALLERY_IMAGE_BYTES && image->format == GALLERY_FORMAT &&
        image->segment_count == GALLERY_SEGMENTS && image->black_mask == GALLERY_BLACK_MASK &&
        image->content_type <= INKTAG_RESOURCE_TYPE_PAGE &&
        get32(image->profile + PROFILE_DIMENSIONS) == GALLERY_DIMENSIONS &&
        image->name[sizeof(image->name) - 1u] == '\0';
}

static void put32(uint8_t *p, uint32_t n)
{
    p[0] = (uint8_t)n;
    p[1] = (uint8_t)(n >> 8);
    p[2] = (uint8_t)(n >> 16);
    p[3] = (uint8_t)(n >> 24);
}

static uint32_t crc_step(uint32_t crc, const uint8_t *p, uint16_t len)
{
    uint8_t bit;
    while (len--) {
        crc ^= *p++;
        for (bit = 0u; bit < 8u; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return crc;
}

static uint32_t image_crc(unsigned long addr)
{
    uint8_t data[PAGE_BYTES];
    uint16_t remaining = BOWTZ_GALLERY_IMAGE_BYTES;
    uint32_t crc = 0xffffffffu;
    while (remaining) {
        uint16_t n = page_chunk(addr, remaining);
        flash_read_page(addr, n, data);
        crc = crc_step(crc, data, n);
        addr += n;
        remaining -= n;
    }
    return ~crc;
}

static int verify_bytes(unsigned long addr, const uint8_t *data, uint16_t len)
{
    uint8_t verify[PAGE_BYTES];
    while (len) {
        uint16_t n = page_chunk(addr, len);
        flash_read_page(addr, n, verify);
        if (memcmp(verify, data, n) != 0) return 0;
        addr += n;
        data += n;
        len -= n;
    }
    return 1;
}

static int program(unsigned long addr, const uint8_t *data, uint16_t len)
{
    uint8_t ram[PAGE_BYTES];
    while (len) {
        uint16_t n = page_chunk(addr, len);
        /* Telink programs with IRQs off and requires a RAM source buffer. */
        memcpy(ram, data, n);
        flash_write_page(addr, n, ram);
        flash_read_page(addr, n, ram);
        if (memcmp(ram, data, n) != 0) return 0;
        addr += n;
        data += n;
        len -= n;
    }
    return 1;
}

static void make_owner(uint8_t owner[OWNER_BYTES], unsigned long base)
{
    put32(owner, OWNER_MAGIC);
    put32(owner + 4u, (uint32_t)base);
    put32(owner + 8u, ~crc_step(0xffffffffu, owner, 8u));
}

static int region_blank(unsigned long addr, unsigned long end)
{
    uint8_t page[PAGE_BYTES];
    uint16_t i;
    for (; addr < end; addr += PAGE_BYTES) {
        flash_read_page(addr, PAGE_BYTES, page);
        for (i = 0u; i < PAGE_BYTES; ++i)
            if (page[i] != 0xffu) return 0;
    }
    return 1;
}

static int erase_sectors(unsigned long addr, unsigned long end)
{
    for (; addr < end; addr += SECTOR_BYTES) {
        flash_erase_sector(addr);
        if (!region_blank(addr, addr + SECTOR_BYTES)) return 0;
    }
    return 1;
}

static int slot_known(uint8_t slot)
{
    uint8_t owner[OWNER_BYTES];
    unsigned long base = slot_base(slot);
    make_owner(owner, base);
    return verify_bytes(base + OWNER_OFFSET, owner, sizeof(owner)) ||
        verify_bytes(base + TAIL_OWNER_OFFSET, owner, sizeof(owner)) ||
        region_blank(base, base + SLOT_BYTES);
}

uint8_t bowtz_gallery_capacity(void)
{
    uint8_t slot;
    if (!jedec_allowed()) {
        gate = GATE_UNCHECKED;
        verified_slots = 0u;
        upload.active = 0u;
        return 0u;
    }
    if (gate == GATE_UNCHECKED) {
        for (slot = 0u; slot < BOWTZ_GALLERY_SLOT_COUNT; ++slot) {
            if (!slot_known(slot)) {
                gate = GATE_DENIED;
                return 0u;
            }
        }
        gate = GATE_ALLOWED;
    }
    return gate == GATE_ALLOWED ? BOWTZ_GALLERY_SLOT_COUNT : 0u;
}

int bowtz_gallery_slot_usable(uint8_t slot)
{
    return slot < BOWTZ_GALLERY_SLOT_COUNT && bowtz_gallery_capacity() && slot_known(slot);
}

static int prepare_slot(uint8_t slot, int adopt)
{
    unsigned long base = slot_base(slot);
    unsigned long tail = base + TAIL_OWNER_OFFSET;
    unsigned long head = base + OWNER_OFFSET;
    unsigned long end = base + SLOT_BYTES;
    uint8_t owner[OWNER_BYTES], marker[4];
    verified_slots &= (uint8_t)~(1u << slot);
    make_owner(owner, base);
    /* Never erase unknown nonblank flash. A fully blank slot needs no erase.
     * Once adoption starts, establish the tail copy before the head copy. */
    if (!verify_bytes(tail, owner, sizeof(owner))) {
        if (!verify_bytes(head, owner, sizeof(owner))) {
            if (!region_blank(base, end)) return 0;
            return !adopt || (program(tail, owner, sizeof(owner)) &&
                program(head, owner, sizeof(owner)));
        }
        /* Resume from head-only ownership after a torn tail erase or write.
         * Invalidate any committed image before erasing payload sectors. */
        flash_read_page(base + MARKER_OFFSET, sizeof(marker), marker);
        if (get32(marker) == VALID_MARKER) {
            put32(marker, 0u);
            if (!program(base + MARKER_OFFSET, marker, sizeof(marker))) return 0;
        }
        if (!erase_sectors(base + SECTOR_BYTES, end) ||
            !program(tail, owner, sizeof(owner))) return 0;
        return erase_sectors(base, base + SECTOR_BYTES) &&
            program(head, owner, sizeof(owner));
    }
    /* Keep the tail copy while erasing the header (invalidates the image),
     * then keep the re-established head copy while erasing the tail. */
    return erase_sectors(base, base + SECTOR_BYTES) &&
        program(head, owner, sizeof(owner)) &&
        erase_sectors(base + SECTOR_BYTES, end) &&
        program(tail, owner, sizeof(owner));
}

static inktag_status_v2_t open_image(uint8_t slot, bowtz_gallery_image_t *out, int force)
{
    uint8_t header[HEADER_BYTES], owner[OWNER_BYTES];
    unsigned long addr;
    uint8_t bit;
    bowtz_gallery_image_t image;
    if (!bowtz_gallery_capacity()) return INKTAG_STATUS_UNSUPPORTED;
    if (slot >= BOWTZ_GALLERY_SLOT_COUNT || (upload.active && upload.slot == slot))
        return INKTAG_STATUS_NOT_FOUND;
    bit = (uint8_t)(1u << slot);
    addr = slot_base(slot);
    flash_read_page(addr, HEADER_BYTES, header);
    make_owner(owner, addr);
    if (get32(header + MARKER_OFFSET) != VALID_MARKER ||
        memcmp(header + OWNER_OFFSET, owner, sizeof(owner)) != 0 ||
        get32(header) != HEADER_MAGIC || get32(header + 4u) != HEADER_VERSION ||
        get32(header + 8u) != GALLERY_DIMENSIONS ||
        get32(header + HEADER_CRC_OFFSET) != ~crc_step(0xffffffffu, header, HEADER_CRC_OFFSET))
        goto not_found;
    image.size = get32(header + 12u);
    image.crc = get32(header + 16u);
    image.created_at = get32(header + 20u);
    image.format = header[24u];
    image.segment_count = header[25u];
    image.black_mask = header[26u];
    image.content_type = header[27u];
    memcpy(image.profile, header + HEADER_PROFILE_OFFSET, sizeof(image.profile));
    memcpy(image.name, header + HEADER_NAME_OFFSET, sizeof(image.name));
    if (!image_valid(&image)) goto not_found;
    if ((force || !(verified_slots & bit)) && image_crc(addr + HEADER_BYTES) != image.crc) {
        verified_slots &= (uint8_t)~bit;
        return force ? INKTAG_STATUS_CHECKSUM_ERROR : INKTAG_STATUS_NOT_FOUND;
    }
    verified_slots |= bit;
    if (out) *out = image;
    return INKTAG_STATUS_OK;

not_found:
    verified_slots &= (uint8_t)~bit;
    return INKTAG_STATUS_NOT_FOUND;
}

int bowtz_gallery_open(uint8_t slot, bowtz_gallery_info_t *info)
{
    bowtz_gallery_image_t image;
    if (open_image(slot, &image, 1) != INKTAG_STATUS_OK) return 0;
    if (info) {
        info->length = image.size;
        info->crc32 = image.crc;
        info->width = BOWTZ_GALLERY_WIDTH;
        info->height = BOWTZ_GALLERY_HEIGHT;
    }
    return 1;
}

uint8_t bowtz_gallery_count(void)
{
    uint8_t count = 0u, slot;
    for (slot = 0u; slot < BOWTZ_GALLERY_SLOT_COUNT; ++slot)
        if (bowtz_gallery_open(slot, 0)) ++count;
    return count;
}

int bowtz_gallery_read(uint8_t slot, uint32_t offset, uint8_t *data, uint16_t length)
{
    unsigned long addr;
    if (slot >= BOWTZ_GALLERY_SLOT_COUNT || offset > BOWTZ_GALLERY_IMAGE_BYTES ||
        length > BOWTZ_GALLERY_IMAGE_BYTES - offset || (!data && length) ||
        !bowtz_gallery_capacity()) return 0;
    if (!(verified_slots & (1u << slot)) && !bowtz_gallery_open(slot, 0)) return 0;
    addr = slot_base(slot) + HEADER_BYTES + offset;
    while (length) {
        uint16_t n = page_chunk(addr, length);
        flash_read_page(addr, n, data);
        addr += n;
        data += n;
        length -= n;
    }
    return 1;
}

static inktag_status_v2_t begin_at(uint8_t slot, const bowtz_gallery_image_t *image)
{
    if (slot >= BOWTZ_GALLERY_SLOT_COUNT) return INKTAG_STATUS_NOT_FOUND;
    if (!image_valid(image)) return INKTAG_STATUS_INCOMPATIBLE;
    if (upload.active) return INKTAG_STATUS_BUSY;
    if (!bowtz_gallery_capacity()) return INKTAG_STATUS_UNSUPPORTED;
    if (!prepare_slot(slot, 1)) {
        gate = GATE_UNCHECKED;
        return INKTAG_STATUS_IO_ERROR;
    }
    upload.slot = slot;
    upload.written = 0u;
    upload.image = *image;
    upload.active = 1u;
    return INKTAG_STATUS_OK;
}

int bowtz_gallery_upload_begin(uint8_t slot, uint32_t length, uint32_t crc32)
{
    bowtz_gallery_image_t image;
    memset(&image, 0, sizeof(image));
    image.size = length;
    image.crc = crc32;
    image.format = GALLERY_FORMAT;
    image.segment_count = GALLERY_SEGMENTS;
    image.black_mask = GALLERY_BLACK_MASK;
    put32(image.profile + PROFILE_DIMENSIONS, GALLERY_DIMENSIONS);
    return begin_at(slot, &image) == INKTAG_STATUS_OK;
}

int bowtz_gallery_upload_write(uint32_t offset, const uint8_t *data, uint16_t length)
{
    unsigned long addr;
    if (!upload.active || !data || !length || offset > upload.written ||
        length > BOWTZ_GALLERY_IMAGE_BYTES - offset || !bowtz_gallery_capacity()) return 0;
    addr = slot_base(upload.slot) + HEADER_BYTES + offset;
    if (offset < upload.written)
        return length <= upload.written - offset && verify_bytes(addr, data, length);
    if (!program(addr, data, length)) {
        bowtz_gallery_upload_abort();
        return 0;
    }
    upload.written += length;
    return 1;
}

inktag_status_v2_t bowtz_gallery_store_commit(void)
{
    uint8_t fields[HEADER_FIELDS_BYTES], marker[4];
    unsigned long addr;
    if (!bowtz_gallery_capacity()) return INKTAG_STATUS_UNSUPPORTED;
    if (!upload.active || upload.written != BOWTZ_GALLERY_IMAGE_BYTES)
        return INKTAG_STATUS_INVALID_STATE;
    addr = slot_base(upload.slot);
    upload.active = 0u;
    if (image_crc(addr + HEADER_BYTES) != upload.image.crc) return INKTAG_STATUS_CHECKSUM_ERROR;
    put32(fields, HEADER_MAGIC);
    put32(fields + 4u, HEADER_VERSION);
    put32(fields + 8u, GALLERY_DIMENSIONS);
    put32(fields + 12u, upload.image.size);
    put32(fields + 16u, upload.image.crc);
    put32(fields + 20u, upload.image.created_at);
    fields[24u] = upload.image.format;
    fields[25u] = upload.image.segment_count;
    fields[26u] = upload.image.black_mask;
    fields[27u] = upload.image.content_type;
    memcpy(fields + HEADER_PROFILE_OFFSET, upload.image.profile, sizeof(upload.image.profile));
    memcpy(fields + HEADER_NAME_OFFSET, upload.image.name, sizeof(upload.image.name));
    put32(fields + HEADER_CRC_OFFSET, ~crc_step(0xffffffffu, fields, HEADER_CRC_OFFSET));
    if (!program(addr, fields, sizeof(fields))) return INKTAG_STATUS_IO_ERROR;
    put32(marker, VALID_MARKER);
    if (!program(addr + MARKER_OFFSET, marker, sizeof(marker))) return INKTAG_STATUS_IO_ERROR;
    verified_slots |= (uint8_t)(1u << upload.slot);
    return INKTAG_STATUS_OK;
}

int bowtz_gallery_upload_commit(void)
{
    return bowtz_gallery_store_commit() == INKTAG_STATUS_OK;
}

void bowtz_gallery_upload_abort(void)
{
    upload.active = 0u;
}

int bowtz_gallery_erase(uint8_t slot)
{
    if (slot >= BOWTZ_GALLERY_SLOT_COUNT || upload.active || !bowtz_gallery_capacity()) return 0;
    if (prepare_slot(slot, 0)) return 1;
    gate = GATE_UNCHECKED;
    return 0;
}

inktag_status_v2_t bowtz_gallery_store_get(uint8_t slot, bowtz_gallery_image_t *image)
{
    return open_image(slot, image, 0);
}

inktag_status_v2_t bowtz_gallery_store_verify(uint8_t slot)
{
    return open_image(slot, 0, 1);
}

inktag_status_v2_t bowtz_gallery_store_begin(uint8_t replace_slot, const bowtz_gallery_image_t *image, uint8_t *slot)
{
    uint8_t i;
    inktag_status_v2_t status;
    if (!image || !slot) return INKTAG_STATUS_INVALID_REQUEST;
    if (!image_valid(image)) return INKTAG_STATUS_INCOMPATIBLE;
    if (upload.active) return INKTAG_STATUS_BUSY;
    if (!bowtz_gallery_capacity()) return INKTAG_STATUS_UNSUPPORTED;
    if (replace_slot != UINT8_MAX) {
        i = replace_slot;
        if (i>=BOWTZ_GALLERY_SLOT_COUNT) return INKTAG_STATUS_NOT_FOUND;
        status = bowtz_gallery_store_get(i, 0);
        if (status!=INKTAG_STATUS_OK && status!=INKTAG_STATUS_NOT_FOUND) return status;
    } else {
        for (i = 0u; i < BOWTZ_GALLERY_SLOT_COUNT; ++i) {
            status = bowtz_gallery_store_get(i, 0);
            if (status == INKTAG_STATUS_NOT_FOUND) break;
            if (status != INKTAG_STATUS_OK) return status;
        }
        if (i == BOWTZ_GALLERY_SLOT_COUNT) return INKTAG_STATUS_NO_SPACE;
    }
    status = begin_at(i, image);
    if (status == INKTAG_STATUS_OK) *slot = i;
    return status;
}

inktag_status_v2_t bowtz_gallery_store_write(uint32_t offset, const uint8_t *data, uint16_t length)
{
    if (!bowtz_gallery_capacity()) return INKTAG_STATUS_UNSUPPORTED;
    if (!upload.active) return INKTAG_STATUS_INVALID_STATE;
    if (bowtz_gallery_upload_write(offset, data, length)) return INKTAG_STATUS_OK;
    return upload.active ? INKTAG_STATUS_INVALID_REQUEST : INKTAG_STATUS_IO_ERROR;
}

inktag_status_v2_t bowtz_gallery_store_read(uint8_t slot, uint32_t offset, uint8_t *data, uint16_t length)
{
    if (!bowtz_gallery_capacity()) return INKTAG_STATUS_UNSUPPORTED;
    if (slot >= BOWTZ_GALLERY_SLOT_COUNT) return INKTAG_STATUS_NOT_FOUND;
    if (offset > BOWTZ_GALLERY_IMAGE_BYTES || length > BOWTZ_GALLERY_IMAGE_BYTES - offset ||
        (!data && length)) return INKTAG_STATUS_INVALID_REQUEST;
    return bowtz_gallery_read(slot, offset, data, length) ? INKTAG_STATUS_OK : INKTAG_STATUS_NOT_FOUND;
}

inktag_status_v2_t bowtz_gallery_store_delete(uint8_t slot)
{
    inktag_status_v2_t status;
    if (upload.active) return INKTAG_STATUS_BUSY;
    status = bowtz_gallery_store_get(slot, 0);
    if (status != INKTAG_STATUS_OK) return status;
    return bowtz_gallery_erase(slot) ? INKTAG_STATUS_OK : INKTAG_STATUS_IO_ERROR;
}

#else /* OFF: deliberately no SDK/flash dependencies */

uint8_t bowtz_gallery_capacity(void) { return 0u; }
uint8_t bowtz_gallery_count(void) { return 0u; }
int bowtz_gallery_slot_usable(uint8_t slot) { (void)slot; return 0; }
int bowtz_gallery_open(uint8_t slot, bowtz_gallery_info_t *info)
{
    (void)slot; (void)info; return 0;
}
int bowtz_gallery_read(uint8_t slot, uint32_t offset, uint8_t *data, uint16_t length)
{
    (void)slot; (void)offset; (void)data; (void)length; return 0;
}
int bowtz_gallery_upload_begin(uint8_t slot, uint32_t length, uint32_t crc32)
{
    (void)slot; (void)length; (void)crc32; return 0;
}
int bowtz_gallery_upload_write(uint32_t offset, const uint8_t *data, uint16_t length)
{
    (void)offset; (void)data; (void)length; return 0;
}
int bowtz_gallery_upload_commit(void) { return 0; }
void bowtz_gallery_upload_abort(void) {}
int bowtz_gallery_erase(uint8_t slot) { (void)slot; return 0; }
inktag_status_v2_t bowtz_gallery_store_get(uint8_t slot, bowtz_gallery_image_t *image)
{ (void)slot; (void)image; return INKTAG_STATUS_UNSUPPORTED; }
inktag_status_v2_t bowtz_gallery_store_verify(uint8_t slot)
{ (void)slot; return INKTAG_STATUS_UNSUPPORTED; }
inktag_status_v2_t bowtz_gallery_store_begin(uint8_t replace_slot, const bowtz_gallery_image_t *image, uint8_t *slot)
{ (void)replace_slot; (void)image; (void)slot; return INKTAG_STATUS_UNSUPPORTED; }
inktag_status_v2_t bowtz_gallery_store_write(uint32_t offset, const uint8_t *data, uint16_t length)
{ (void)offset; (void)data; (void)length; return INKTAG_STATUS_UNSUPPORTED; }
inktag_status_v2_t bowtz_gallery_store_commit(void) { return INKTAG_STATUS_UNSUPPORTED; }
inktag_status_v2_t bowtz_gallery_store_read(uint8_t slot, uint32_t offset, uint8_t *data, uint16_t length)
{ (void)slot; (void)offset; (void)data; (void)length; return INKTAG_STATUS_UNSUPPORTED; }
inktag_status_v2_t bowtz_gallery_store_delete(uint8_t slot)
{ (void)slot; return INKTAG_STATUS_UNSUPPORTED; }

#endif

bool bowtz_gallery_store_ready(void) { return bowtz_gallery_capacity() != 0u; }
uint8_t bowtz_gallery_store_slot_count(void) { return bowtz_gallery_capacity(); }
void bowtz_gallery_store_abort(void) { bowtz_gallery_upload_abort(); }
