#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "epd.h"
#include "epd_spi.h"
#include "reference_ui.h"
#include "drivers.h"
#include "stack/ble/ble.h"

uint8_t epd_buffer[EPD_PLANE_SIZE];
RAM uint8_t epd_update_state = 0;
static RAM uint8_t clock_frame_valid = 0u;
static RAM uint8_t clock_partial_count = 0u;
static RAM uint32_t clock_frame_unix = 0u;
static RAM uint32_t clock_frame_generation = 0u;
static RAM uint8_t clock_partial_pending = 0u;
static RAM battery_reading_t clock_frame_reading;

#if BOWTZ_CLOCK_PARTIAL_REFRESH
static uint8_t telemetry_unchanged(const battery_reading_t *current)
{
    char before[40],after[40];
    ref_ui_telemetry_text(&clock_frame_reading,before);
    ref_ui_telemetry_text(current,after);
    return (uint8_t)(strcmp(before,after)==0 &&
        clock_frame_reading.percent==current->percent &&
        clock_frame_reading.valid==current->valid);
}
#endif

void epd_buffer_clear(void)
{
    memset(epd_buffer, 0x00, EPD_PLANE_SIZE);
}

void epd_pixel(int16_t x, int16_t y)
{
    if (x < 0 || y < 0 || x >= EPD_WIDTH || y >= EPD_HEIGHT) return;
    epd_buffer[(int32_t)y * EPD_LINE_BYTES + (x >> 3)] |= (uint8_t)(0x80 >> (x & 7));
}

void epd_init(void)
{
    epd_buffer_clear();
    epd_update_state = 0u;
    clock_frame_valid = 0u;
    clock_partial_count = 0u;
}

static void epd_write_full_clock_planes(uint32_t unix_time,const battery_reading_t *reading)
{
    epd_buffer_clear();
    ref_ui_frame(0u,unix_time,reading);
    ref_ui_clock_digits(unix_time);
    EPD_420_write_plane(0x24u,epd_buffer,EPD_PLANE_SIZE);
    epd_buffer_clear();
    ref_ui_frame(1u,unix_time,reading);
    EPD_420_write_plane(0x26u,epd_buffer,EPD_PLANE_SIZE);
}

void epd_display(uint32_t unix_time, uint8_t ble_connected, uint16_t battery_mv, uint8_t force_full)
{
    uint8_t partial = 0u;
    battery_reading_t current = *battery_get_reading();
    (void)ble_connected;
    (void)battery_mv; /* legacy caller argument; cached telemetry is shared */
    if (epd_update_state) return;
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    partial = (uint8_t)(!force_full && clock_frame_valid &&
        clock_frame_generation == EPD_420_generation &&
        unix_time / 86400u == clock_frame_unix / 86400u &&
        telemetry_unchanged(&current) &&
        clock_partial_count < REF_CLOCK_FULL_EVERY - 1u);
#else
    (void)force_full;
#endif
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    /* Keep the controller initialized across ordinary partial updates. The
     * reference driver only resets on first use or after deep hibernation. */
    if (!partial) EPD_420_init();
#else
    EPD_420_init();
#endif
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    if (partial) {
        /* Reconstruct the old black clock from retained time, not framebuffer
         * RAM (which is not retained). Both controller planes are white and
         * identical outside this black-only window, preserving physical red
         * ink there during the SSD1683 differential waveform.
         */
        epd_buffer_clear();
        ref_ui_clock_digits(clock_frame_unix);
        EPD_420_write_bw_previous(epd_buffer);
        EPD_420_write_plane(0x24u, epd_buffer, EPD_PLANE_SIZE);
        epd_buffer_clear();
        ref_ui_clock_digits(unix_time);
        EPD_420_write_bw_window(epd_buffer, REF_CLOCK_X, REF_CLOCK_Y, REF_CLOCK_W, REF_CLOCK_H);
        if (EPD_420_refresh_bw_start()) {
            ++clock_partial_count;
            clock_partial_pending = 1u;
        } else {
            /* No BUSY edge means this controller did not accept 0xDC. Retry
             * visibly with a normal full B/W/R frame in this same update. */
            EPD_420_init();
            epd_write_full_clock_planes(unix_time,&current);
            EPD_420_refresh_start();
            clock_partial_count=0u;
            clock_partial_pending=0u;
            clock_frame_reading=current;
        }
    } else
#endif
    {
        epd_write_full_clock_planes(unix_time,&current);
        EPD_420_refresh_start();
        clock_partial_count = 0u;
        clock_partial_pending = 0u;
        clock_frame_reading = current;
    }
    (void)partial;
    clock_frame_unix = unix_time;
    clock_frame_generation = EPD_420_generation;
    clock_frame_valid = 1u;
    epd_update_state = 1u;
}

uint8_t epd_state_handler(void)
{
    if (epd_update_state && !EPD_420_is_busy()) {
#if BOWTZ_CLOCK_PARTIAL_REFRESH
        if (clock_partial_pending) {
            /* Restore ordinary B/W+RED controller RAM without a waveform.
             * Later explicit refresh/static-mode commands must never replay
             * a previous-frame B/W bitmap as visible red pixels.
             */
            epd_buffer_clear();
            ref_ui_frame(0u, clock_frame_unix, &clock_frame_reading);
            ref_ui_clock_digits(clock_frame_unix);
            EPD_420_write_plane(0x24u, epd_buffer, EPD_PLANE_SIZE);
            epd_buffer_clear();
            ref_ui_frame(1u, clock_frame_unix, &clock_frame_reading);
            EPD_420_write_plane(0x26u, epd_buffer, EPD_PLANE_SIZE);
            clock_partial_pending = 0u;
        }
#endif
        EPD_420_sleep();
        epd_update_state = 0u;
    }
    return epd_update_state;
}
