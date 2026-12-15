/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_RENDER_H
#define OL_RENDER_H

#include "ol_gfx.h"
#include "ol_app.h"

#define OL_SCREEN_WIDTH 320
#define OL_SCREEN_HEIGHT 240

/* band fournit w × h pixels réutilisés dès le retour de flush. */
void ol_render_audiobooks(void *state, ol_sys_t *sys, ol_gfx_band_t *band);
void ol_render_settings(void *state, ol_sys_t *sys, ol_gfx_band_t *band);
int ol_render_frame(ol_sys_t *sys, ol_gfx_band_t *band,
                    void (*flush)(void *user, const ol_gfx_band_t *band), void *user);
#endif
