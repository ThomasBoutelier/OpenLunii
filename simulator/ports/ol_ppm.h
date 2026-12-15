/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_PPM_H
#define OL_PPM_H

#include <stdio.h>
#include "gfx/ol_render.h"

static inline void ol_ppm_band(void *user, const ol_gfx_band_t *b)
{
    FILE *f = user;
    if (!b->y0) fprintf(f, "P6\n%u %u\n255\n", b->w, OL_SCREEN_HEIGHT);
    for (size_t i = 0; i < (size_t)b->w * b->h; i++) {
        unsigned p = b->px[i];
        unsigned char rgb[3] = {(p >> 11)*255/31, ((p >> 5)&63)*255/63, (p&31)*255/31};
        fwrite(rgb, sizeof rgb, 1, f);
    }
}
#endif
