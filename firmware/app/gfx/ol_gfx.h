/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_GFX_H
#define OL_GFX_H

#include "core/ol_common.h"

#define OL_RGB565(r,g,b) ((uint16_t)((((r) & 248u) << 8) | (((g) & 252u) << 3) | (((b) & 255u) >> 3)))

typedef struct {
    uint16_t *px;
    uint16_t w;
    int16_t y0;
    uint16_t h;
} ol_gfx_band_t;

void ol_gfx_fill_rect(ol_gfx_band_t *b, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t color);
void ol_gfx_hline(ol_gfx_band_t *b, int16_t x, int16_t y, uint16_t w, uint16_t color);
size_t ol_gfx_text_width(const char *text, unsigned scale);
/* Limite en pixels. Le texte trop long se termine par trois points si la place suffit. */
void ol_gfx_draw_text(ol_gfx_band_t *b, int16_t x, int16_t y, const char *text,
                      unsigned scale, uint16_t max_width, uint16_t color);
void ol_gfx_progress_bar(ol_gfx_band_t *b, int16_t x, int16_t y, uint16_t w, uint16_t h,
                         uint32_t value, uint32_t total, uint16_t track, uint16_t ink);
#endif
