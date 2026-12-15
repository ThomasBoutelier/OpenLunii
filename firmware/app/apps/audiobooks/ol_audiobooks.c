/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_app.h"
#include "gfx/ol_render.h"

static void ol_open_book(ol_sys_t *app, int idx)
{
    if (idx < 0 || idx >= app->library.count) return;
    if (idx == app->current_book) {
        (void)ol_player_play(&app->player);
        return;
    }
    ol_player_unload(&app->player);
    app->current_book = -1;
    const char *id = app->library.books[idx].id;
    int r = ol_library_load_book(&app->ports.fs, id, &app->scratch, &app->book);
    if (r != OL_OK) {
        app->last_error = r;
        app->arena.audiobooks.ui.screen = OL_SCREEN_LIBRARY;
        return;
    }
    uint16_t ch = 0;
    uint32_t pos = 0;
    const ol_progress_entry_t *e = ol_progress_get(&app->progress, id);
    if (e != NULL) {
        ch = e->chapter;
        pos = e->position_ms;
    }
    ol_player_load(&app->player, &app->book, ch, pos);
    app->current_book = (int16_t)idx;
    (void)ol_player_play(&app->player);
}

static void ol_execute(ol_sys_t *app, ol_action_t a)
{
    switch (a.type) {
    case OL_ACT_NONE:
        break;
    case OL_ACT_OPEN_BOOK:
        ol_open_book(app, a.arg);
        break;
    case OL_ACT_TOGGLE_PAUSE:
        (void)ol_player_toggle(&app->player);
        break;
    case OL_ACT_SEEK:
        (void)ol_player_seek_relative(&app->player, a.arg);
        break;
    case OL_ACT_GOTO_CHAPTER:
        (void)ol_player_goto_chapter(&app->player, (uint16_t)a.arg);
        break;
    case OL_ACT_CYCLE_SLEEP_TIMER:
        ol_sys_cycle_sleep(app);
        break;
    case OL_ACT_CYCLE_SETTING:
        break;
    }
}

static int ol_init(void *state, ol_sys_t *sys)
{
    ol_audiobooks_state_t *books = state;
    if (!sys->library_ready) {
        sys->last_error = ol_library_scan(&sys->library, &sys->ports.fs, &sys->scratch);
        if (sys->last_error != OL_OK) return sys->last_error;
        sys->library_ready = true;
        ol_ui_init(&sys->resume_ui);
        const ol_progress_entry_t *last = ol_progress_last(&sys->progress);
        if (last) {
            int idx = ol_library_find(&sys->library, last->book_id);
            if (idx >= 0) sys->resume_ui.library_sel = (uint16_t)idx;
        }
    }
    books->ui = sys->resume_ui;
    return OL_OK;
}

static void ol_suspend(void *state, ol_sys_t *sys)
{
    ol_audiobooks_state_t *books = state;
    sys->resume_ui = books->ui;
}

static bool ol_event(void *state, ol_sys_t *sys, ol_event_t evt)
{
    ol_audiobooks_state_t *books = state;
    ol_ui_context_t ctx = ol_app_ui_context(sys);
    ol_ui_t before = books->ui;
    ol_action_t action = ol_ui_handle(&books->ui, evt, &ctx);
    ol_execute(sys, action);
    return action.type != OL_ACT_NONE || before.screen != books->ui.screen ||
           before.library_sel != books->ui.library_sel || before.chapter_sel != books->ui.chapter_sel;
}

const ol_app_desc_t ol_audiobooks_app = {
    .id = "audiobooks", .name = "Livres audio", .required_caps = OL_CAP_SCREEN_320X240,
    .state_size = sizeof(ol_audiobooks_state_t), .init = ol_init, .event = ol_event,
    .render = ol_render_audiobooks, .suspend = ol_suspend
};
