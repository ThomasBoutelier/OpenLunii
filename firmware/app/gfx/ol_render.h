/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_RENDER_H
#define OL_RENDER_H

#include "ol_gfx.h"
#include "ol_app.h"

#define OL_SCREEN_WIDTH 320
#define OL_SCREEN_HEIGHT 240

/* band fournit w × h pixels réutilisés dès le retour de flush. */
int ol_render_frame(const ol_app_t *app, const ol_fs_port_t *fs, ol_gfx_band_t *band,
                    void (*flush)(void *user, const ol_gfx_band_t *band), void *user, uint32_t now_ms);
#endif
