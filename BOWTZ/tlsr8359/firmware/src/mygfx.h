#pragma once
#include <stdint.h>

#ifndef PROGMEM
#define PROGMEM
#endif

typedef struct
{
    uint16_t bitmapOffset;
    uint8_t width;
    uint8_t height;
    uint8_t xAdvance;
    int8_t xOffset;
    int8_t yOffset;
} GFXglyph;

typedef struct
{
    uint8_t *bitmap;
    GFXglyph *glyph;
    uint16_t first;
    uint16_t last;
    uint8_t yAdvance;
} GFXfont;

int16_t gfx_draw_char(char c, int16_t x, int16_t baseline_y, const GFXfont *font, uint8_t scale);
int16_t gfx_draw_str(const char *s, int16_t x, int16_t baseline_y, const GFXfont *font, uint8_t scale);
int16_t gfx_str_width(const char *s, const GFXfont *font, uint8_t scale);

extern const GFXfont Dialog_plain_16;
extern const GFXfont DSEG14_Classic_Mini_Regular_40;
