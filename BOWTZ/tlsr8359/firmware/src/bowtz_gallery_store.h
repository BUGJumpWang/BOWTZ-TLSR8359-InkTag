#ifndef BOWTZ_GALLERY_STORE_H
#define BOWTZ_GALLERY_STORE_H

#include "inktag_protocol_core.h"

/* OFF until the board's JEDEC and native SDK/OTA erase boundaries are
 * physically qualified. To opt in, set BOWTZ_GALLERY_STORE_ENABLE=1 and
 * BOWTZ_GALLERY_EXPECTED_JEDEC to the measured supported JEDEC ID (0xMMTTDD,
 * manufacturer/type/density in wire order). With opt-in only, zero uses the
 * supported 512 KiB runtime JEDEC allowlist for board qualification builds. */
#ifndef BOWTZ_GALLERY_STORE_ENABLE
#define BOWTZ_GALLERY_STORE_ENABLE 0
#endif
#ifndef BOWTZ_GALLERY_EXPECTED_JEDEC
#define BOWTZ_GALLERY_EXPECTED_JEDEC 0u
#endif

#define BOWTZ_GALLERY_SLOT_COUNT 2u
#define BOWTZ_GALLERY_SECTORS_PER_SLOT 8u
#define BOWTZ_GALLERY_WIDTH 400u
#define BOWTZ_GALLERY_HEIGHT 300u
#define BOWTZ_GALLERY_PLANE_BYTES 15000u
#define BOWTZ_GALLERY_IMAGE_BYTES (2u * BOWTZ_GALLERY_PLANE_BYTES)

typedef struct {
    uint32_t length;
    uint32_t crc32;
    uint16_t width;
    uint16_t height;
} bowtz_gallery_info_t;

/* Only slots 0–1 are available, after JEDEC admission and a blank/owned check.
 * The 0x70000–0x77fff legacy resource partition is never accessed here.
 * Count is the number containing valid images. Images are raw InkTag wire
 * BWR: BW plane followed by red plane; no inversion or
 * rotation is performed in storage. CRC is CRC-32/ISO-HDLC over both planes. */
uint8_t bowtz_gallery_capacity(void);
uint8_t bowtz_gallery_count(void);
/* True only for a wholly blank slot or a recognized BOWTZ-owned slot. */
int bowtz_gallery_slot_usable(uint8_t slot);
/* Revalidates header and image CRC; info may be NULL to check validity only. */
int bowtz_gallery_open(uint8_t slot, bowtz_gallery_info_t *info);
/* Read uses a CRC-verified slot; call open to explicitly revalidate before a
 * new download/display. Returns success only for the whole requested range. */
int bowtz_gallery_read(uint8_t slot, uint32_t offset, uint8_t *data, uint16_t length);

/* All int results: 1 on success, 0 otherwise. Synchronous, single caller,
 * single active upload; serialize with OTA and display/flash operations.
 * The caller must enforce the board's flash-safe voltage/power policy before
 * each begin/write/commit/erase. No flash mutation is done by abort.
 * Begin prepares a blank or gallery-owned slot; unknown nonblank slots are
 * refused. Replacing an occupied, gallery-owned slot is destructive
 * and non-atomic. The other slot is never modified by the upload or erase. */
int bowtz_gallery_upload_begin(uint8_t slot, uint32_t length, uint32_t crc32);
/* Append at the next offset, or retry an entirely written, byte-identical
 * range. Invalid requests do not advance the upload. Program failure aborts. */
int bowtz_gallery_upload_write(uint32_t offset, const uint8_t *data, uint16_t length);
/* Incomplete commit leaves the upload active; full commit ends it even on
 * CRC or flash failure. The slot is published only after flash verification. */
int bowtz_gallery_upload_commit(void);
void bowtz_gallery_upload_abort(void);
/* Erase clears the image but retains ownership tags. It is rejected while
 * an upload is active; abort first if necessary. */
int bowtz_gallery_erase(uint8_t slot);

/* UINT8_MAX requests automatic allocation. An explicit valid slot may be
 * empty or occupied; the unchanged other slot is never used for staging. */
typedef struct {
    uint32_t size;
    uint32_t crc;
    uint32_t created_at;
    uint8_t format;
    uint8_t segment_count;
    uint8_t black_mask;
    uint8_t content_type;
    uint8_t profile[INKTAG_STORED_IMAGE_PROFILE_BYTES];
    char name[INKTAG_STORED_IMAGE_NAME_BYTES];
} bowtz_gallery_image_t;

bool bowtz_gallery_store_ready(void);
uint8_t bowtz_gallery_store_slot_count(void);
inktag_status_v2_t bowtz_gallery_store_get(uint8_t slot, bowtz_gallery_image_t *image);
inktag_status_v2_t bowtz_gallery_store_read(uint8_t slot, uint32_t offset, uint8_t *data, uint16_t length);
inktag_status_v2_t bowtz_gallery_store_verify(uint8_t slot);
inktag_status_v2_t bowtz_gallery_store_begin(uint8_t replace_slot, const bowtz_gallery_image_t *image, uint8_t *slot);
inktag_status_v2_t bowtz_gallery_store_write(uint32_t offset, const uint8_t *data, uint16_t length);
inktag_status_v2_t bowtz_gallery_store_commit(void);
void bowtz_gallery_store_abort(void);
inktag_status_v2_t bowtz_gallery_store_delete(uint8_t slot);

#endif
