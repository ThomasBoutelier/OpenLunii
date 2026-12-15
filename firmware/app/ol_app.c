/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_app.h"

int ol_app_init(ol_app_t *app, const ol_app_ports_t *ports, uint32_t now_ms)
{
    return ol_sys_init(app, ports, now_ms, OL_CAP_SCREEN_320X240 | OL_CAP_WHEEL_10POS | OL_CAP_VOLUME_POT);
}

void ol_app_handle_event(ol_app_t *app, ol_event_t evt, uint32_t now_ms)
{
    ol_sys_handle_event(app, evt, now_ms);
}

void ol_app_tick(ol_app_t *app, uint32_t now_ms)
{
    ol_sys_tick(app, now_ms);
}

void ol_app_audio_event(ol_app_t *app, ol_audio_event_t evt, uint32_t now_ms)
{
    ol_sys_audio_event(app, evt, now_ms);
}

void ol_app_power_event(ol_app_t *app, ol_power_event_t evt, uint32_t now_ms)
{
    ol_sys_power_event(app, evt, now_ms);
}

void ol_app_volume_event(ol_app_t *app, int percent)
{
    ol_sys_volume_event(app, percent);
}

const ol_ui_t *ol_app_ui(const ol_app_t *app)
{
    if (app->foreground == &ol_settings_app) return &app->arena.settings.ui;
    return &app->arena.audiobooks.ui;
}

ol_ui_context_t ol_app_ui_context(const ol_app_t *app)
{
    ol_ui_context_t c = {0};
    c.book_count = app->library.count;
    c.current_book = app->current_book;
    c.seek_step_ms = app->seek_step_ms;
    if (app->current_book >= 0) {
        c.chapter_count = app->book.chapter_count;
        c.current_chapter = ol_player_chapter(&app->player);
    }
    return c;
}

const ol_book_summary_t *ol_app_selected_book(const ol_app_t *app)
{
    uint16_t index = app->foreground == &ol_settings_app ? app->resume_ui.library_sel
                                                         : ol_app_ui(app)->library_sel;
    return index < app->library.count ? &app->library.books[index] : NULL;
}
