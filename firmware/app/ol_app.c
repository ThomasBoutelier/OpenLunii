/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_app.h"

#include <string.h>

static const uint32_t k_seek_steps_ms[] = {10000u, 30000u, 60000u};

static void commit(ol_app_t *app)
{
    if (!app->progress.dirty) return;
    if (ol_progress_commit(&app->progress) == OL_OK) {
        app->last_commit_ms = app->now_ms;
        app->save_count++;
    }
    /* En cas d'échec, `dirty` reste vrai : nouvel essai au prochain tick. */
}

static void on_progress(void *user, const char *book_id, uint16_t chapter, uint32_t position_ms,
                        ol_save_reason_t reason)
{
    ol_app_t *app = (ol_app_t *)user;
    ol_progress_set(&app->progress, book_id, chapter, position_ms);
    if (reason != OL_SAVE_PERIODIC ||
        (uint32_t)(app->now_ms - app->last_commit_ms) >= OL_AUTOSAVE_INTERVAL_MS) {
        commit(app);
    }
}

int ol_app_init(ol_app_t *app, const ol_app_ports_t *ports, uint32_t now_ms)
{
    memset(app, 0, sizeof *app);
    app->volume = 75;
    app->ports = *ports;
    app->now_ms = now_ms;
    app->last_commit_ms = now_ms;
    app->current_book = -1;
    app->seek_step_ms = 30000u;
    ol_ui_init(&app->ui);
    ol_player_init(&app->player, ports->audio, on_progress, app);

    (void)ol_progress_load(&app->progress, ports->progress_store);
    int r = ol_library_scan(&app->library, &app->ports.fs, &app->scratch);
    app->last_error = r;

    /* Présélectionner le dernier livre écouté (sans lancer la lecture). */
    const ol_progress_entry_t *last = ol_progress_last(&app->progress);
    if (last != NULL) {
        int idx = ol_library_find(&app->library, last->book_id);
        if (idx >= 0) app->ui.library_sel = (uint16_t)idx;
    }
    return r;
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
    return app->ui.library_sel < app->library.count ? &app->library.books[app->ui.library_sel] : NULL;
}

void ol_app_volume_event(ol_app_t *app, int percent)
{
    app->volume = (uint8_t)(percent < 0 ? 0 : percent > 100 ? 100 : percent);
}

static void open_book(ol_app_t *app, int idx)
{
    if (idx < 0 || idx >= app->library.count) return;
    if (idx == app->current_book) {
        (void)ol_player_play(&app->player); /* même livre : reprise */
        return;
    }
    ol_player_unload(&app->player); /* la pause éventuelle sauvegarde l'ancien livre */
    app->current_book = -1;
    const char *id = app->library.books[idx].id;
    int r = ol_library_load_book(&app->ports.fs, id, &app->scratch, &app->book);
    if (r != OL_OK) {
        app->last_error = r;
        app->ui.screen = OL_SCREEN_LIBRARY;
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

static void execute(ol_app_t *app, ol_action_t a)
{
    switch (a.type) {
    case OL_ACT_NONE:
        break;
    case OL_ACT_OPEN_BOOK:
        open_book(app, a.arg);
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
        ol_sleep_timer_set(&app->sleep, app->now_ms, ol_sleep_timer_next_value(app->sleep.minutes));
        break;
    case OL_ACT_CYCLE_SETTING:
        if (a.arg == OL_SETTING_SLEEP_TIMER) {
            ol_sleep_timer_set(&app->sleep, app->now_ms,
                               ol_sleep_timer_next_value(app->sleep.minutes));
        } else if (a.arg == OL_SETTING_SEEK_STEP) {
            size_t i = 0;
            while (i < OL_ARRAY_SIZE(k_seek_steps_ms) && k_seek_steps_ms[i] != app->seek_step_ms) i++;
            app->seek_step_ms = k_seek_steps_ms[(i + 1) % OL_ARRAY_SIZE(k_seek_steps_ms)];
        }
        break;
    }
}

void ol_app_handle_event(ol_app_t *app, ol_event_t evt, uint32_t now_ms)
{
    app->now_ms = now_ms;
    ol_ui_context_t ctx = ol_app_ui_context(app);
    execute(app, ol_ui_handle(&app->ui, evt, &ctx));
}

void ol_app_tick(ol_app_t *app, uint32_t now_ms)
{
    app->now_ms = now_ms;
    if (ol_sleep_timer_expired(&app->sleep, now_ms)) {
        ol_player_pause(&app->player); /* sauvegarde immédiate via OL_SAVE_PAUSE */
    }
    ol_player_tick(&app->player);
    /* Réessayer une écriture échouée, sans dépasser la fréquence autorisée. */
    if (app->progress.dirty &&
        (uint32_t)(now_ms - app->last_commit_ms) >= OL_AUTOSAVE_INTERVAL_MS) {
        commit(app);
    }
}

void ol_app_audio_event(ol_app_t *app, ol_audio_event_t evt, uint32_t now_ms)
{
    app->now_ms = now_ms;
    ol_player_on_audio_event(&app->player, evt);
}

void ol_app_power_event(ol_app_t *app, ol_power_event_t evt, uint32_t now_ms)
{
    app->now_ms = now_ms;
    if (evt == OL_POWER_BATTERY_OK) {
        app->low_battery = false;
        return;
    }
    if (app->player.state == OL_PLAYER_PLAYING) {
        ol_player_pause(&app->player);
    } else if (app->player.book != NULL) {
        ol_progress_set(&app->progress, app->book.id, ol_player_chapter(&app->player),
                        ol_player_position_ms(&app->player));
    }
    if (evt == OL_POWER_LOW_BATTERY) app->low_battery = true;
    commit(app);
}
