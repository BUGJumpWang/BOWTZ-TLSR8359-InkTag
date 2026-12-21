#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "../inktag_bowtz_plane.h"

static void check_pair(uint8_t bw_wire, uint8_t red_wire,
                       uint8_t bw_ram, uint8_t red_ram)
{
    uint8_t bw = bw_wire;
    uint8_t red = red_wire;

    /* Both controller RAMs use inverse polarity to InkTag's wire planes. */
    inktag_bowtz_invert_plane(&bw, 1u);
    inktag_bowtz_invert_plane(&red, 1u);
    assert(bw == bw_ram);
    assert(red == red_ram);

    /* Restore canonical transfer bytes after the SPI write. */
    inktag_bowtz_invert_plane(&bw, 1u);
    inktag_bowtz_invert_plane(&red, 1u);
    assert(bw == bw_wire);
    assert(red == red_wire);
}

int main(void)
{
    /* InkTag wire plane values:
     * white = BW 1, red 1 (no accent);
     * black = BW 0, red 1;
     * red   = BW 1, red 0.
     */
    check_pair(0xFFu, 0xFFu, 0x00u, 0x00u);
    check_pair(0x00u, 0xFFu, 0xFFu, 0x00u);
    check_pair(0xFFu, 0x00u, 0x00u, 0xFFu);

    inktag_bowtz_invert_plane(0, 0u);
    puts("BOWTZ black/red plane polarity tests: PASS");
    return 0;
}
