/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_BMP_H
#define OL_BMP_H

#include "ol_gfx.h"
#include "ol_fs.h"

/* Le port et le chemin restent valides jusqu'à la dernière bande. */
typedef struct {
    const ol_fs_port_t *fs;
    const char *path;
    uint16_t w, h, stride;
    bool top_down;
} ol_bmp_t;

int ol_bmp_open(ol_bmp_t *bmp, const ol_fs_port_t *fs, const char *path);
int ol_bmp_draw(const ol_bmp_t *bmp, ol_gfx_band_t *band, int16_t x, int16_t y, unsigned step);
#endif
