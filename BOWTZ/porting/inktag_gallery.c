#ifdef CHIP_TYPE
#include "tl_common.h"
#include "drivers.h"
#include "app_config.h"
#define GALLERY_RAM RAM
#else
#include <string.h>
#define GALLERY_RAM
#endif

#include "inktag_gallery.h"
#include "bowtz_gallery_store.h"
#include "inktag_packbits.h"

/* The port drives only the fixed 400x300 dual 1bpp native screen. This
 * format stores canonical InkTag bytes, not inverted controller RAM. */
#define GALLERY_WIDTH BOWTZ_GALLERY_WIDTH
#define GALLERY_HEIGHT BOWTZ_GALLERY_HEIGHT
#define GALLERY_PLANE_BYTES BOWTZ_GALLERY_PLANE_BYTES
#define GALLERY_IMAGE_BYTES BOWTZ_GALLERY_IMAGE_BYTES
#define GALLERY_FORMAT 2u
#define GALLERY_SEGMENTS 2u
#define GALLERY_BLACK_MASK 1u
#define GALLERY_NONE UINT8_MAX
#define GALLERY_INFO_SIZE 34u
#define GALLERY_LIST_PREFIX 19u
#define GALLERY_READ_PREFIX 9u
#define GALLERY_MAX_READ 232u
#define GALLERY_MIN_INTERVAL 30u
#define GALLERY_MAX_INTERVAL 86400u

typedef struct {
    bool active;
    uint8_t slot;
    uint8_t transaction;
    bool compressed;
    uint32_t written;
    uint32_t expected_crc;
    uint32_t crc;
    inktag_status_v2_t sink_status;
} gallery_upload_t;

static GALLERY_RAM gallery_upload_t upload;
static GALLERY_RAM uint32_t interval;
static GALLERY_RAM uint32_t last_started;
static GALLERY_RAM uint8_t displayed_slot;
static GALLERY_RAM uint8_t rendering_slot = GALLERY_NONE;

bool inktag_gallery_enabled(void)
{
    return bowtz_gallery_store_slot_count() != 0u;
}

uint16_t inktag_gallery_total_sectors(void)
{
    return bowtz_gallery_store_slot_count() * BOWTZ_GALLERY_SECTORS_PER_SLOT;
}

bool inktag_gallery_slideshow_supported(void)
{
    return bowtz_gallery_store_slot_count() >= 2u;
}

bool inktag_gallery_upload_active(void)
{
    return upload.active;
}

void inktag_gallery_abort_upload(void)
{
    if (upload.active) bowtz_gallery_store_abort();
    memset(&upload, 0, sizeof(upload));
}

bool inktag_gallery_slideshow_active(void)
{
    return interval != 0u;
}

void inktag_gallery_stop(void)
{
    interval = 0u;
}

static bool compatible(const bowtz_gallery_image_t *image,
                       const inktag_gallery_context_t *ctx)
{
    return image->size == GALLERY_IMAGE_BYTES && image->format == GALLERY_FORMAT &&
           image->segment_count == GALLERY_SEGMENTS &&
           image->black_mask == GALLERY_BLACK_MASK &&
           memcmp(image->profile, ctx->screen_profile,
                  INKTAG_STORED_IMAGE_PROFILE_BYTES) == 0;
}

typedef struct {
    uint16_t occupied;
    uint16_t compatible;
    uint16_t playable;
    uint16_t largest_free_run;
    uint8_t first;
    uint8_t successor;
} gallery_snapshot_t;

/* One pass gives info counts and the next playable sparse ID. Store lookups
 * return committed metadata only; a staged upload never appears in a snapshot. */
static inktag_status_v2_t snapshot(const inktag_gallery_context_t *ctx,
                                  gallery_snapshot_t *scan)
{
    uint16_t id, free_run = 0u;
    uint8_t slots = bowtz_gallery_store_slot_count();
    memset(scan, 0, sizeof(*scan));
    scan->first = GALLERY_NONE;
    scan->successor = GALLERY_NONE;
    for (id = 0u; id < slots; ++id) {
        bowtz_gallery_image_t image;
        inktag_status_v2_t status = bowtz_gallery_store_get((uint8_t)id, &image);
        if (status == INKTAG_STATUS_NOT_FOUND) {
            if (++free_run > scan->largest_free_run)
                scan->largest_free_run = free_run;
            continue;
        }
        if (status != INKTAG_STATUS_OK) return status;
        free_run = 0u;
        ++scan->occupied;
        if (!compatible(&image, ctx)) continue;
        ++scan->compatible;
        if (image.content_type != INKTAG_RESOURCE_TYPE_IMAGE) continue;
        ++scan->playable;
        if (scan->first == GALLERY_NONE) scan->first = (uint8_t)id;
        if (id > displayed_slot && scan->successor == GALLERY_NONE)
            scan->successor = (uint8_t)id;
    }
    return INKTAG_STATUS_OK;
}

static inktag_status_v2_t get_info(const inktag_gallery_context_t *ctx,
                                  uint8_t *out)
{
    gallery_snapshot_t scan;
    uint16_t slots = bowtz_gallery_store_slot_count();
    uint16_t free_slots;
    inktag_status_v2_t status = snapshot(ctx, &scan);
    if (status != INKTAG_STATUS_OK) return status;
    free_slots = slots - scan.occupied;
    out[0] = 1u;
    inktag_write_u16_le(out + 1u, GALLERY_WIDTH);
    inktag_write_u16_le(out + 3u, GALLERY_HEIGHT);
    inktag_write_u32_le(out + 5u, GALLERY_IMAGE_BYTES);
    inktag_write_u16_le(out + 9u, BOWTZ_GALLERY_SECTORS_PER_SLOT);
    inktag_write_u16_le(out + 11u, slots * BOWTZ_GALLERY_SECTORS_PER_SLOT);
    inktag_write_u16_le(out + 13u, free_slots * BOWTZ_GALLERY_SECTORS_PER_SLOT);
    inktag_write_u16_le(out + 15u, scan.largest_free_run * BOWTZ_GALLERY_SECTORS_PER_SLOT);
    inktag_write_u16_le(out + 17u, scan.occupied);
    inktag_write_u16_le(out + 19u, scan.compatible);
    inktag_write_u16_le(out + 21u, scan.playable);
    inktag_write_u16_le(out + 23u, scan.occupied - scan.compatible);
    out[25] = inktag_gallery_slideshow_active();
    inktag_write_u32_le(out + 26u, interval);
    inktag_write_u16_le(out + 30u, free_slots); /* fixed slots fit individually */
    inktag_write_u16_le(out + 32u, slots);
    return INKTAG_STATUS_OK;
}

static inktag_status_v2_t list(const inktag_gallery_context_t *ctx,
    uint8_t after, uint8_t *out, uint16_t capacity, uint16_t *length)
{
    uint16_t id, slots = bowtz_gallery_store_slot_count();
    uint16_t start = after == GALLERY_NONE ? 0u : (uint16_t)after + 1u;
    uint16_t done_size = (uint16_t)(2u + (slots + 7u) / 8u);
    bowtz_gallery_image_t image;
    inktag_status_v2_t status;
    for (id = start; id < slots; ++id) {
        uint8_t name_length = 0u;
        status = bowtz_gallery_store_get((uint8_t)id, &image);
        if (status == INKTAG_STATUS_NOT_FOUND) continue;
        if (status != INKTAG_STATUS_OK) return status;
        while (name_length < INKTAG_STORED_IMAGE_NAME_BYTES - 1u &&
               image.name[name_length] != '\0') ++name_length;
        if (capacity < GALLERY_LIST_PREFIX + name_length)
            return INKTAG_STATUS_INTERNAL_ERROR;
        out[0] = 0u;
        out[1] = (uint8_t)id;
        out[2] = image.content_type;
        out[3] = image.format;
        out[4] = image.segment_count;
        out[5] = compatible(&image, ctx);
        out[6] = name_length;
        memcpy(out + 7u, image.profile + 5u, 4u); /* width, height LE */
        inktag_write_u32_le(out + 11u, image.size);
        inktag_write_u32_le(out + 15u, image.created_at);
        memcpy(out + GALLERY_LIST_PREFIX, image.name, name_length);
        *length = (uint16_t)(GALLERY_LIST_PREFIX + name_length);
        return INKTAG_STATUS_OK;
    }
    if (capacity < done_size) return INKTAG_STATUS_INTERNAL_ERROR;
    memset(out, 0, done_size);
    out[0] = 1u;
    out[1] = GALLERY_NONE;
    for (id = 0u; id < slots; ++id) {
        status = bowtz_gallery_store_get((uint8_t)id, &image);
        if (status == INKTAG_STATUS_NOT_FOUND) continue;
        if (status != INKTAG_STATUS_OK) return status;
        out[2u + id / 8u] |= (uint8_t)(1u << (id % 8u));
    }
    *length = done_size;
    return INKTAG_STATUS_OK;
}

static inktag_status_v2_t read_resource(const uint8_t *payload,
    uint8_t *out, uint16_t capacity, uint16_t *length)
{
    uint8_t slot = payload[0];
    uint32_t offset = inktag_read_u32_le(payload + 1u);
    uint16_t count = payload[5];
    bowtz_gallery_image_t image;
    inktag_status_v2_t status;
    if (count == 0u) return INKTAG_STATUS_INVALID_REQUEST;
    if (capacity <= GALLERY_READ_PREFIX) return INKTAG_STATUS_INTERNAL_ERROR;
    status = bowtz_gallery_store_get(slot, &image);
    if (status != INKTAG_STATUS_OK) return status;
    if (offset >= image.size) return INKTAG_STATUS_INVALID_REQUEST;
    if (offset == 0u) {
        status = bowtz_gallery_store_verify(slot);
        if (status != INKTAG_STATUS_OK) return status;
    }
    if (count > GALLERY_MAX_READ) count = GALLERY_MAX_READ;
    if (count > capacity - GALLERY_READ_PREFIX) count = capacity - GALLERY_READ_PREFIX;
    if (count > image.size - offset) count = (uint16_t)(image.size - offset);
    status = bowtz_gallery_store_read(slot, offset, out + GALLERY_READ_PREFIX, count);
    if (status != INKTAG_STATUS_OK) return status;
    out[0] = slot;
    inktag_write_u32_le(out + 1u, offset);
    inktag_write_u32_le(out + 5u, image.size);
    *length = (uint16_t)(GALLERY_READ_PREFIX + count);
    return INKTAG_STATUS_OK;
}

static void reconcile_playback(const inktag_gallery_context_t *ctx)
{
    gallery_snapshot_t scan;
    if (interval != 0u && (snapshot(ctx, &scan) != INKTAG_STATUS_OK ||
                          scan.playable < 2u)) inktag_gallery_stop();
}

static inktag_status_v2_t clear_resources(const inktag_gallery_context_t *ctx,
    uint8_t scope, uint16_t *removed)
{
    uint16_t id;
    uint8_t slots = bowtz_gallery_store_slot_count();
    for (id = 0u; id < slots; ++id) {
        bowtz_gallery_image_t image;
        inktag_status_v2_t status = bowtz_gallery_store_get((uint8_t)id, &image);
        if (status == INKTAG_STATUS_NOT_FOUND) continue;
        if (status != INKTAG_STATUS_OK) return status;
        if (scope == INKTAG_RESOURCE_CLEAR_INCOMPATIBLE && compatible(&image, ctx))
            continue;
        status = bowtz_gallery_store_delete((uint8_t)id);
        if (status != INKTAG_STATUS_OK) return status;
        ++*removed;
    }
    return INKTAG_STATUS_OK;
}

static inktag_status_v2_t begin(const inktag_gallery_context_t *ctx,
    const inktag_protocol_request_t *request, uint8_t *out)
{
    inktag_stored_image_descriptor_t descriptor;
    bowtz_gallery_image_t image;
    uint8_t slot;
    inktag_status_v2_t status = inktag_stored_image_descriptor_decode(
        request->payload, request->payload_length, &descriptor);
    if (status != INKTAG_STATUS_OK) return status;
    if (descriptor.content_type > INKTAG_RESOURCE_TYPE_PAGE)
        return INKTAG_STATUS_UNSUPPORTED;
    if (!inktag_transfer_descriptor_matches(&descriptor.transfer, GALLERY_FORMAT,
                GALLERY_SEGMENTS, GALLERY_IMAGE_BYTES) ||
        descriptor.transfer.segment_size[0] != GALLERY_PLANE_BYTES ||
        descriptor.transfer.segment_size[1] != GALLERY_PLANE_BYTES ||
        (descriptor.transfer.black_mask & ~INKTAG_TRANSFER_DESCRIPTOR_FLAG_PACKBITS_RLE) !=
            GALLERY_BLACK_MASK ||
        memcmp(descriptor.screen_profile, ctx->screen_profile,
               INKTAG_STORED_IMAGE_PROFILE_BYTES) != 0)
        return INKTAG_STATUS_INCOMPATIBLE;
    memset(&image, 0, sizeof(image));
    image.size = GALLERY_IMAGE_BYTES;
    image.crc = descriptor.transfer.expected_crc;
    image.created_at = ctx->created_unix;
    image.format = GALLERY_FORMAT;
    image.segment_count = GALLERY_SEGMENTS;
    image.black_mask = GALLERY_BLACK_MASK;
    image.content_type = descriptor.content_type;
    memcpy(image.name, descriptor.name, sizeof(image.name));
    memcpy(image.profile, descriptor.screen_profile, sizeof(image.profile));
    status = bowtz_gallery_store_begin(descriptor.replace_slot, &image, &slot);
    if (status != INKTAG_STATUS_OK) return status;
    upload.active = true;
    upload.slot = slot;
    upload.transaction = request->transaction_id;
    upload.compressed = (descriptor.transfer.black_mask &
                         INKTAG_TRANSFER_DESCRIPTOR_FLAG_PACKBITS_RLE) != 0u;
    upload.written = 0u;
    upload.expected_crc = image.crc;
    upload.crc = UINT32_MAX;
    out[0] = INKTAG_TRANSFER_OBJECT_STORED_IMAGE;
    out[1] = slot;
    inktag_write_u16_le(out + 2u, ctx->max_write_chunk);
    out[4] = GALLERY_SEGMENTS;
    /* An in-place replacement may remove one of the playable rows at BEGIN.
     * Never report playback as running with an insufficient set after abort. */
    reconcile_playback(ctx);
    return INKTAG_STATUS_OK;
}

static bool write_stage(void *context, uint8_t *data, uint16_t length)
{
    (void)context;
    upload.sink_status = bowtz_gallery_store_write(upload.written, data, length);
    if (upload.sink_status != INKTAG_STATUS_OK) return false;
    upload.crc = inktag_crc32_update(upload.crc, data, length);
    upload.written += length;
    return true;
}

static inktag_status_v2_t write_chunk(const inktag_gallery_context_t *ctx,
    const inktag_protocol_request_t *request, uint8_t *out)
{
    const uint8_t *payload = request->payload;
    uint16_t length = request->payload_length;
    uint16_t prefix = upload.compressed ? 6u : 4u;
    uint16_t decoded;
    if (length <= prefix || length - 4u > ctx->max_write_chunk ||
        inktag_read_u32_le(payload) != upload.written)
        return INKTAG_STATUS_INVALID_REQUEST;
    decoded = upload.compressed ? inktag_read_u16_le(payload + 4u) :
                                 (uint16_t)(length - prefix);
    if (decoded == 0u || decoded > GALLERY_IMAGE_BYTES - upload.written)
        return INKTAG_STATUS_INVALID_REQUEST;
    upload.sink_status = INKTAG_STATUS_OK;
    if (upload.compressed) {
        uint16_t encoded = (uint16_t)(length - prefix);
        if (encoded > UINT8_MAX || !inktag_packbits_validate_block(payload + prefix,
                                                        (uint8_t)encoded, decoded))
            return INKTAG_STATUS_INVALID_REQUEST;
        if (!inktag_packbits_stream_block(payload + prefix, (uint8_t)encoded,
                                          decoded, write_stage, NULL)) goto failed;
    } else if (!write_stage(NULL, (uint8_t *)(payload + prefix), decoded)) {
        goto failed;
    }
    inktag_write_u32_le(out, upload.written);
    return INKTAG_STATUS_OK;
failed:
    {
        inktag_status_v2_t status = upload.sink_status;
        inktag_gallery_abort_upload();
        return status == INKTAG_STATUS_OK ? INKTAG_STATUS_IO_ERROR : status;
    }
}

static bool valid_upload(const inktag_protocol_request_t *request)
{
    return upload.active && upload.transaction == request->transaction_id;
}

static inktag_status_v2_t commit(const inktag_gallery_context_t *ctx, uint8_t *out)
{
    inktag_status_v2_t status;
    uint8_t slot = upload.slot;
    if (upload.written != GALLERY_IMAGE_BYTES) return INKTAG_STATUS_INVALID_STATE;
    if ((upload.crc ^ UINT32_MAX) != upload.expected_crc) {
        inktag_gallery_abort_upload();
        return INKTAG_STATUS_CHECKSUM_ERROR;
    }
    status = bowtz_gallery_store_commit();
    inktag_gallery_abort_upload();
    if (status == INKTAG_STATUS_OK) {
        out[0] = slot;
        reconcile_playback(ctx);
    }
    return status;
}

inktag_status_v2_t inktag_gallery_read_plane(uint8_t slot, uint8_t segment,
                                            uint8_t *plane, uint16_t size)
{
    if (rendering_slot == GALLERY_NONE || slot != rendering_slot)
        return INKTAG_STATUS_INVALID_STATE;
    if (!plane || segment >= GALLERY_SEGMENTS || size != GALLERY_PLANE_BYTES)
        return INKTAG_STATUS_INVALID_REQUEST;
    return bowtz_gallery_store_read(slot, segment * GALLERY_PLANE_BYTES, plane, size);
}

static inktag_status_v2_t render(const inktag_gallery_context_t *ctx, uint8_t slot,
                                 bool *playable)
{
    bowtz_gallery_image_t image;
    inktag_status_v2_t status;
    if (!ctx->render) return INKTAG_STATUS_UNSUPPORTED;
    status = bowtz_gallery_store_get(slot, &image);
    if (status != INKTAG_STATUS_OK) return status;
    if (!compatible(&image, ctx)) return INKTAG_STATUS_INCOMPATIBLE;
    status = bowtz_gallery_store_verify(slot);
    if (status != INKTAG_STATUS_OK) return status;
    rendering_slot = slot;
    status = ctx->render(ctx->render_context, slot);
    rendering_slot = GALLERY_NONE;
    if (status == INKTAG_STATUS_OK) {
        *playable = image.content_type == INKTAG_RESOURCE_TYPE_IMAGE;
        displayed_slot = slot;
        last_started = ctx->now_seconds;
    }
    return status;
}

static inktag_status_v2_t display(const inktag_gallery_context_t *ctx,
    const inktag_protocol_request_t *request, inktag_gallery_reply_t *result)
{
    uint8_t mode;
    uint8_t slot;
    uint32_t next_interval = interval;
    bool playable;
    inktag_status_v2_t status;
    if (request->payload_length == 0u) return INKTAG_STATUS_INVALID_REQUEST;
    mode = request->payload[0];
    if (mode == INKTAG_DISPLAY_MODE_RESOURCE) {
        if (request->payload_length != 2u) return INKTAG_STATUS_INVALID_REQUEST;
        slot = request->payload[1];
    } else if (mode == INKTAG_DISPLAY_MODE_SLIDESHOW) {
        gallery_snapshot_t scan;
        if (request->payload_length != 5u) return INKTAG_STATUS_INVALID_REQUEST;
        next_interval = inktag_read_u32_le(request->payload + 1u);
        if (next_interval < GALLERY_MIN_INTERVAL || next_interval > GALLERY_MAX_INTERVAL)
            return INKTAG_STATUS_INVALID_REQUEST;
        if (!inktag_gallery_slideshow_supported()) return INKTAG_STATUS_UNSUPPORTED;
        status = snapshot(ctx, &scan);
        if (status != INKTAG_STATUS_OK) return status;
        if (scan.playable < 2u) return INKTAG_STATUS_INVALID_STATE;
        slot = scan.first;
    } else {
        return INKTAG_STATUS_UNSUPPORTED;
    }
    status = render(ctx, slot, &playable);
    if (status != INKTAG_STATUS_OK) return status;
    interval = playable ? next_interval : 0u;
    result->display_mode = interval ? INKTAG_DISPLAY_MODE_SLIDESHOW :
                                      INKTAG_DISPLAY_MODE_RESOURCE;
    result->display_started = true;
    return INKTAG_STATUS_OK;
}

bool inktag_gallery_poll(const inktag_gallery_context_t *ctx)
{
    gallery_snapshot_t scan;
    uint8_t slot;
    bool playable;
    if (!ctx || !ctx->screen_profile || !interval || ctx->flash_blocked ||
        ctx->display_blocked || upload.active ||
        ctx->now_seconds - last_started < interval) return false;
    if (snapshot(ctx, &scan) != INKTAG_STATUS_OK || scan.playable < 2u) {
        inktag_gallery_stop();
        return false;
    }
    slot = scan.successor != GALLERY_NONE ? scan.successor : scan.first;
    if (render(ctx, slot, &playable) != INKTAG_STATUS_OK) {
        inktag_gallery_stop();
        return false;
    }
    return true;
}

inktag_status_v2_t inktag_gallery_command(const inktag_gallery_context_t *ctx,
    const inktag_protocol_request_t *request, uint8_t *out, uint16_t capacity,
    inktag_gallery_reply_t *result)
{
    inktag_status_v2_t status;
    const uint8_t *p;
    uint16_t n;
    uint16_t count = 0u;
    if (!result) return INKTAG_STATUS_INTERNAL_ERROR;
    memset(result, 0, sizeof(*result));
    if (!ctx || !ctx->screen_profile || !request || (capacity && !out))
        return INKTAG_STATUS_INTERNAL_ERROR;
    n = request->payload_length;
    p = request->payload;
    if (n && !p) return INKTAG_STATUS_INVALID_REQUEST;
    if (request->opcode == INKTAG_CMD_TRANSFER_ABORT) {
        if (n != 0u) return INKTAG_STATUS_INVALID_REQUEST;
        if (!valid_upload(request)) return INKTAG_STATUS_INVALID_STATE;
        inktag_gallery_abort_upload();
        return INKTAG_STATUS_OK;
    }
    if (ctx->flash_blocked) return INKTAG_STATUS_BUSY;
    if (!inktag_gallery_enabled()) return INKTAG_STATUS_UNSUPPORTED;
    if (request->opcode == INKTAG_CMD_DISPLAY_ACTION) {
        if (n != 1u) return INKTAG_STATUS_INVALID_REQUEST;
        if (p[0] != INKTAG_DISPLAY_ACTION_PAUSE || !inktag_gallery_slideshow_supported())
            return INKTAG_STATUS_UNSUPPORTED;
        inktag_gallery_stop();
        return INKTAG_STATUS_OK;
    }
    switch (request->opcode) {
    case INKTAG_CMD_GET_RESOURCE_INFO:
        if (n != 0u) return INKTAG_STATUS_INVALID_REQUEST;
        if (upload.active) return INKTAG_STATUS_BUSY;
        if (capacity < GALLERY_INFO_SIZE) return INKTAG_STATUS_INTERNAL_ERROR;
        status = get_info(ctx, out);
        if (status == INKTAG_STATUS_OK) result->length = GALLERY_INFO_SIZE;
        return status;
    case INKTAG_CMD_LIST_RESOURCES:
        if (n != 1u) return INKTAG_STATUS_INVALID_REQUEST;
        if (upload.active) return INKTAG_STATUS_BUSY;
        return list(ctx, p[0], out, capacity, &result->length);
    case INKTAG_CMD_READ_RESOURCE:
        if (n != 6u) return INKTAG_STATUS_INVALID_REQUEST;
        if (upload.active) return INKTAG_STATUS_BUSY;
        return read_resource(p, out, capacity, &result->length);
    case INKTAG_CMD_DELETE_RESOURCE:
        if (n != 1u) return INKTAG_STATUS_INVALID_REQUEST;
        if (upload.active || ctx->display_blocked) return INKTAG_STATUS_BUSY;
        if (ctx->write_blocked) return INKTAG_STATUS_LOW_POWER;
        status = bowtz_gallery_store_delete(p[0]);
        if (status == INKTAG_STATUS_OK) {
            result->resources_changed = true;
            reconcile_playback(ctx);
        }
        return status;
    case INKTAG_CMD_CLEAR_RESOURCES:
        if (n != 1u || p[0] > INKTAG_RESOURCE_CLEAR_INCOMPATIBLE)
            return INKTAG_STATUS_INVALID_REQUEST;
        if (upload.active || ctx->display_blocked) return INKTAG_STATUS_BUSY;
        if (capacity < 2u) return INKTAG_STATUS_INTERNAL_ERROR;
        if (ctx->write_blocked) return INKTAG_STATUS_LOW_POWER;
        status = clear_resources(ctx, p[0], &count);
        if (count) {
            result->resources_changed = true;
            reconcile_playback(ctx);
        }
        if (status == INKTAG_STATUS_OK) {
            inktag_write_u16_le(out, count);
            result->length = 2u;
        }
        return status;
    case INKTAG_CMD_TRANSFER_BEGIN:
        if (upload.active || ctx->display_blocked) return INKTAG_STATUS_BUSY;
        if (capacity < 5u || !ctx->max_write_chunk) return INKTAG_STATUS_INTERNAL_ERROR;
        if (ctx->write_blocked) return INKTAG_STATUS_LOW_POWER;
        status = begin(ctx, request, out);
        if (status == INKTAG_STATUS_OK) result->length = 5u;
        return status;
    case INKTAG_CMD_TRANSFER_WRITE:
        if (!valid_upload(request)) return INKTAG_STATUS_INVALID_STATE;
        if (ctx->display_blocked) return INKTAG_STATUS_BUSY;
        if (capacity < 4u) return INKTAG_STATUS_INTERNAL_ERROR;
        if (ctx->write_blocked) {
            inktag_gallery_abort_upload();
            return INKTAG_STATUS_LOW_POWER;
        }
        status = write_chunk(ctx, request, out);
        if (status == INKTAG_STATUS_OK) result->length = 4u;
        return status;
    case INKTAG_CMD_GET_TRANSFER_STATUS:
        if (n != 0u) return INKTAG_STATUS_INVALID_REQUEST;
        if (capacity < 11u) return INKTAG_STATUS_INTERNAL_ERROR;
        memset(out, 0, 11u);
        if (upload.active) {
            out[0] = 1u;
            out[1] = INKTAG_TRANSFER_OBJECT_STORED_IMAGE;
            out[2] = upload.transaction;
            inktag_write_u32_le(out + 3u, upload.written);
            inktag_write_u32_le(out + 7u, GALLERY_IMAGE_BYTES);
        }
        result->length = 11u;
        return INKTAG_STATUS_OK;
    case INKTAG_CMD_TRANSFER_COMMIT:
        if (n != 0u) return INKTAG_STATUS_INVALID_REQUEST;
        if (!valid_upload(request)) return INKTAG_STATUS_INVALID_STATE;
        if (ctx->display_blocked) return INKTAG_STATUS_BUSY;
        if (capacity < 1u) return INKTAG_STATUS_INTERNAL_ERROR;
        if (ctx->write_blocked) {
            inktag_gallery_abort_upload();
            return INKTAG_STATUS_LOW_POWER;
        }
        status = commit(ctx, out);
        if (status == INKTAG_STATUS_OK) {
            result->length = 1u;
            result->resources_changed = true;
        }
        return status;
    case INKTAG_CMD_SET_DISPLAY_MODE:
        if (upload.active || ctx->display_blocked) return INKTAG_STATUS_BUSY;
        return display(ctx, request, result);
    default:
        return INKTAG_STATUS_UNSUPPORTED;
    }
}
