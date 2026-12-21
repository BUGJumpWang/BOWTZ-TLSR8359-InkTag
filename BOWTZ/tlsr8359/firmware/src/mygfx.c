#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "mygfx.h"
#include "epd.h"

/* 字体位图直接复用 oleddisplay 生成的 GFX 字体（Dialog_plain_16 / DSEG14 数码管 40px） */
#include "font16.h"
#include "font_60.h"

static void draw_glyph_bitmap(int16_t x, int16_t y, const uint8_t *bmp, uint8_t w, uint8_t h, uint8_t scale)
{
    /* Adafruit_GFX GFXfont bitmaps are a continuous MSB-first bitstream.
     * Rows are NOT padded to whole bytes. The old row-byte indexing shifted
     * every row of glyphs whose width was not byte-aligned (e.g. 26px digits).
     */
    uint16_t pixel_index = 0;
    uint8_t bits = 0;
    uint8_t row, col;

    for (row = 0; row < h; row++)
    {
        for (col = 0; col < w; col++)
        {
            if ((pixel_index & 0x07u) == 0u)
                bits = bmp[pixel_index >> 3];

            if (bits & 0x80u)
            {
                if (scale <= 1)
                {
                    epd_pixel(x + col, y + row);
                }
                else
                {
                    uint8_t dy, dx;
                    for (dy = 0; dy < scale; dy++)
                        for (dx = 0; dx < scale; dx++)
                            epd_pixel(x + col * scale + dx, y + row * scale + dy);
                }
            }

            bits <<= 1;
            pixel_index++;
        }
    }
}

int16_t gfx_draw_char(char c, int16_t x, int16_t baseline_y, const GFXfont *font, uint8_t scale)
{
    const GFXglyph *g;

    if ((uint8_t)c < font->first || (uint8_t)c > font->last)
        return x;

    g = &font->glyph[(uint8_t)c - font->first];
    if (g->width == 0 || g->height == 0)
        return x + g->xAdvance * scale;

    draw_glyph_bitmap(x + g->xOffset * scale,
                      baseline_y + g->yOffset * scale,
                      font->bitmap + g->bitmapOffset,
                      g->width, g->height, scale);

    return x + g->xAdvance * scale;
}

int16_t gfx_draw_str(const char *s, int16_t x, int16_t baseline_y, const GFXfont *font, uint8_t scale)
{
    while (*s)
    {
        x = gfx_draw_char(*s, x, baseline_y, font, scale);
        s++;
    }
    return x;
}

int16_t gfx_str_width(const char *s, const GFXfont *font, uint8_t scale)
{
    int16_t w = 0;
    while (*s)
    {
        uint8_t c = (uint8_t)*s;
        if (c >= font->first && c <= font->last)
            w += font->glyph[c - font->first].xAdvance * scale;
        s++;
    }
    return w;
}
