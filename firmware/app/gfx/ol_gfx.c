/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_gfx.h"

#include "../../third_party/font8x8/font8x8_basic.h"
#include "../../third_party/font8x8/font8x8_ext_latin.h"

void ol_gfx_fill_rect(ol_gfx_band_t *b, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    int left = x < 0 ? 0 : x;
    int right = x + w < b->w ? x + w : b->w;
    int top = y < b->y0 ? b->y0 : y;
    int bottom = y + h < b->y0 + b->h ? y + h : b->y0 + b->h;
    for (int row = top; row < bottom; row++)
        for (int col = left; col < right; col++)
            b->px[(size_t)(row - b->y0) * b->w + col] = color;
}

void ol_gfx_hline(ol_gfx_band_t *b, int16_t x, int16_t y, uint16_t w, uint16_t color)
{
    ol_gfx_fill_rect(b, x, y, w, 1, color);
}

/* Consomme un point de code valide ou un seul octet mal formé. */
static unsigned ol_next_char(const char **text)
{
    const unsigned char *p = (const unsigned char *)*text;
    unsigned first = *p++;
    ++*text;
    if (first < 128) return first;
    if (first < 0xc2 || first > 0xf4) return '?';
    unsigned count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
    unsigned value = first & (0x3fu >> count);
    for (unsigned i = 0; i < count; i++) {
        if ((p[i] & 0xc0) != 0x80) return '?';
        value = (value << 6) | (p[i] & 63u);
    }
    if ((count == 2 && value < 0x800) || (count == 3 && value < 0x10000) ||
        (value >= 0xd800 && value <= 0xdfff) || value > 0x10ffff) return '?';
    *text += count;
    return value;
}

size_t ol_gfx_text_width(const char *text, unsigned scale)
{
    if (scale < 1 || scale > 4) return 0;
    size_t width = 0;
    while (*text) {
        ol_next_char(&text);
        if (SIZE_MAX - width < 8 * scale) return SIZE_MAX;
        width += 8 * scale;
    }
    return width;
}

void ol_gfx_draw_text(ol_gfx_band_t *b, int16_t x, int16_t y, const char *text,
                      unsigned scale, uint16_t max_width, uint16_t color)
{
    if (scale < 1 || scale > 4 || y >= b->y0 + b->h || y + (int)(8 * scale) <= b->y0) return;
    unsigned cells = max_width / (8 * scale);
    unsigned dots = ol_gfx_text_width(text, scale) > max_width ? (cells < 3 ? cells : 3) : 0;
    for (unsigned i = 0; i < cells && *text; i++) {
        unsigned c = i >= cells - dots ? '.' : ol_next_char(&text);
        const char *glyph = c >= 160 && c <= 255 ? font8x8_ext_latin[c - 160]
                                                 : font8x8_basic[c < 128 ? c : '?'];
        for (unsigned row = 0; row < 8; row++) {
            for (unsigned col = 0; col < 8; col++) {
                int xx = x + (int)((8 * i + col) * scale);
                int yy = y + (int)(row * scale);
                if (xx <= INT16_MAX && yy <= INT16_MAX && ((unsigned char)glyph[row] & (1u << col)))
                    ol_gfx_fill_rect(b, xx, yy, scale, scale, color);
            }
        }
    }
}

void ol_gfx_progress_bar(ol_gfx_band_t *b, int16_t x, int16_t y, uint16_t w, uint16_t h,
                         uint32_t value, uint32_t total, uint16_t track, uint16_t ink)
{
    ol_gfx_fill_rect(b, x, y, w, h, track);
    if (total) {
        uint16_t filled = (uint16_t)((uint64_t)w * (value < total ? value : total) / total);
        ol_gfx_fill_rect(b, x, y, filled, h, ink);
    }
}
