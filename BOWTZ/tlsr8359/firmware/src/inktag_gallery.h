#ifndef INKTAG_GALLERY_H
#define INKTAG_GALLERY_H

#include "inktag_protocol_core.h"

/* Caller owns transport, command privilege policy and display arbitration.
 * Invoke from the main loop, never an ATT/OTA interrupt. Gallery flash stays
 * off by default; an opt-in build still requires store admission at runtime. */
typedef struct {
    const uint8_t *screen_profile; /* 17-byte wire record; stable during call */
    uint32_t now_seconds;          /* monotonic across disconnect and sleep */
    uint32_t created_unix;         /* 0 if no valid wall clock */
    uint16_t max_write_chunk;      /* ATT value capacity minus (3 + 4) bytes */
    bool flash_blocked;            /* OTA/recovery: blocks all gallery I/O */
    bool write_blocked;            /* unsafe or unknown battery voltage */
    bool display_blocked;          /* refresh/direct transfer/other display owner */
    void *render_context;
    /* Start a real asynchronous refresh. Read two canonical native planes via
     * inktag_gallery_read_plane() into the existing EPD scratch buffer. Do
     * not start a waveform if a read fails. Return OK only after starting it.
     * The adapter sends COMPLETE once the physical refresh has finished. */
    inktag_status_v2_t (*render)(void *context, uint8_t slot);
} inktag_gallery_context_t;

typedef struct {
    uint16_t length;
    uint8_t display_mode; /* nonzero on successful RESOURCE/SLIDESHOW start */
    bool display_started; /* send existing async display COMPLETE, never inline */
    bool resources_changed; /* successful persistent change; optional event */
} inktag_gallery_reply_t;

bool inktag_gallery_enabled(void);
uint16_t inktag_gallery_total_sectors(void);
bool inktag_gallery_slideshow_supported(void);
bool inktag_gallery_upload_active(void);
void inktag_gallery_abort_upload(void); /* RAM-only; safe at OTA/disconnect */
bool inktag_gallery_slideshow_active(void);
void inktag_gallery_stop(void); /* RAM-only, leaves the current pixels in place */

/* Dispatch 0x18..0x1c, object 02 0x10..0x14, modes 5/6 and action 3 only.
 * capacity is the usable reply payload after the opcode/tx/status prefix.
 * On error result is empty; never issue a second response from render(). */
inktag_status_v2_t inktag_gallery_command(const inktag_gallery_context_t *ctx,
    const inktag_protocol_request_t *request, uint8_t *out, uint16_t capacity,
    inktag_gallery_reply_t *result);

/* Advances an active slideshow offline. Returns true only when a physical
 * refresh has been started. No protocol transaction/completion for auto steps.
 * Keep calling while disconnected; don't reset the schedule on disconnect. */
bool inktag_gallery_poll(const inktag_gallery_context_t *ctx);

/* Only call from render(), after command/poll has verified payload CRC and
 * flash ownership. Segment 0 = BW, segment 1 = accent, native pre-inversion. */
inktag_status_v2_t inktag_gallery_read_plane(uint8_t slot, uint8_t segment,
    uint8_t *plane, uint16_t size);

#endif
