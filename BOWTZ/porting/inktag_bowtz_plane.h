#ifndef INKTAG_BOWTZ_PLANE_H
#define INKTAG_BOWTZ_PLANE_H

#include <stdint.h>

/*
 * The InkTag V2 1bpp plane encoders use 1 = white/non-accent and
 * 0 = black/accent. The BOWTZ HINK-E042A31-A1 panel's controller RAM
 * uses the opposite bit polarity for both RAM 0x24 (BW) and 0x26 (red),
 * as confirmed by the owner's direct-image tests:
 * - before conversion, red plane produced a red background/white glyphs;
 * - after red-only conversion, red became correct but BW became inverted.
 *
 * Invert a plane immediately before writing its controller RAM, and invert
 * it again afterward if the shared staging buffer must retain wire bytes.
 */
static void inktag_bowtz_invert_plane(uint8_t *data, uint16_t length)
{
    uint16_t i;
    if (data == 0) return;
    for (i = 0u; i < length; ++i)
        data[i] = (uint8_t)(data[i] ^ 0xFFu);
}

#endif
