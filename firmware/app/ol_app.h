/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_APP_H
#define OL_APP_H

#include "sys/ol_sys.h"

typedef ol_sys_t ol_app_t;

int ol_app_init(ol_app_t *app, const ol_app_ports_t *ports, uint32_t now_ms);
void ol_app_handle_event(ol_app_t *app, ol_event_t evt, uint32_t now_ms);
void ol_app_tick(ol_app_t *app, uint32_t now_ms);
void ol_app_audio_event(ol_app_t *app, ol_audio_event_t evt, uint32_t now_ms);
void ol_app_power_event(ol_app_t *app, ol_power_event_t evt, uint32_t now_ms);

void ol_app_volume_event(ol_app_t *app, int percent);
const ol_book_summary_t *ol_app_selected_book(const ol_app_t *app);

const ol_ui_t *ol_app_ui(const ol_app_t *app);
ol_ui_context_t ol_app_ui_context(const ol_app_t *app);

#endif
