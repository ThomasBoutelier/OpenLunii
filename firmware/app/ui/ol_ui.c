/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_ui.h"

const char *ol_screen_name(ol_screen_t s)
{
    switch (s) {
    case OL_SCREEN_LIBRARY: return "LIBRARY";
    case OL_SCREEN_PLAYER: return "PLAYER";
    case OL_SCREEN_CHAPTERS: return "CHAPTERS";
    case OL_SCREEN_SETTINGS: return "SETTINGS";
    }
    return "?";
}

void ol_ui_init(ol_ui_t *ui)
{
    *ui = (ol_ui_t){0};
    ui->screen = OL_SCREEN_LIBRARY;
}

static const ol_action_t k_none = {OL_ACT_NONE, 0};

static ol_action_t act(ol_action_type_t t, int32_t arg)
{
    ol_action_t a = {t, arg};
    return a;
}

/* Sélection circulaire : la molette boucle (plus simple pour un enfant
 * qu'une butée silencieuse). */
static uint16_t wrap_step(uint16_t sel, uint16_t count, int dir)
{
    if (count == 0) return 0;
    if (dir > 0) return (uint16_t)((sel + 1u) % count);
    return (uint16_t)(sel == 0 ? count - 1u : sel - 1u);
}

static void open_settings(ol_ui_t *ui)
{
    ui->settings_return = ui->screen;
    ui->settings_sel = 0;
    ui->screen = OL_SCREEN_SETTINGS;
}

ol_action_t ol_ui_handle(ol_ui_t *ui, ol_event_t evt, const ol_ui_context_t *ctx)
{
    int dir = (evt == OL_EVT_WHEEL_CW) ? 1 : (evt == OL_EVT_WHEEL_CCW) ? -1 : 0;

    /* Raccourcis globaux. */
    if (evt == OL_EVT_HOME_LONG) {
        if (ui->screen != OL_SCREEN_SETTINGS) open_settings(ui);
        return k_none;
    }
    if (evt == OL_EVT_PAUSE && ctx->current_book >= 0 && ui->screen != OL_SCREEN_SETTINGS) {
        return act(OL_ACT_TOGGLE_PAUSE, 0);
    }
    if (evt == OL_EVT_PAUSE_LONG && ctx->current_book >= 0) {
        return act(OL_ACT_CYCLE_SLEEP_TIMER, 0);
    }

    switch (ui->screen) {
    case OL_SCREEN_LIBRARY:
        if (ui->library_sel >= ctx->book_count) ui->library_sel = 0;
        if (dir != 0) {
            ui->library_sel = wrap_step(ui->library_sel, ctx->book_count, dir);
        } else if (evt == OL_EVT_OK && ctx->book_count > 0) {
            ui->screen = OL_SCREEN_PLAYER;
            return act(OL_ACT_OPEN_BOOK, ui->library_sel);
        } else if (evt == OL_EVT_HOME && ctx->current_book >= 0) {
            /* Maison depuis la bibliothèque : revenir au lecteur en cours. */
            ui->screen = OL_SCREEN_PLAYER;
        }
        break;

    case OL_SCREEN_PLAYER:
        if (ctx->current_book < 0) {
            ui->screen = OL_SCREEN_LIBRARY;
            break;
        }
        if (dir != 0) {
            return act(OL_ACT_SEEK, dir * (int32_t)ctx->seek_step_ms);
        }
        if (evt == OL_EVT_OK && ctx->chapter_count > 0) {
            ui->chapter_sel = ctx->current_chapter;
            ui->screen = OL_SCREEN_CHAPTERS;
        } else if (evt == OL_EVT_HOME) {
            ui->library_sel = (uint16_t)ctx->current_book;
            ui->screen = OL_SCREEN_LIBRARY;
        }
        break;

    case OL_SCREEN_CHAPTERS:
        if (dir != 0) {
            ui->chapter_sel = wrap_step(ui->chapter_sel, ctx->chapter_count, dir);
        } else if (evt == OL_EVT_OK) {
            ui->screen = OL_SCREEN_PLAYER;
            return act(OL_ACT_GOTO_CHAPTER, ui->chapter_sel);
        } else if (evt == OL_EVT_HOME || evt == OL_EVT_OK_LONG) {
            ui->screen = OL_SCREEN_PLAYER; /* retour sans changer de chapitre */
        }
        break;

    case OL_SCREEN_SETTINGS:
        if (dir != 0) {
            ui->settings_sel = wrap_step(ui->settings_sel, OL_SETTING_COUNT, dir);
        } else if (evt == OL_EVT_OK) {
            return act(OL_ACT_CYCLE_SETTING, ui->settings_sel);
        } else if (evt == OL_EVT_HOME || evt == OL_EVT_PAUSE) {
            ui->screen = ui->settings_return;
            if (ui->screen == OL_SCREEN_SETTINGS) ui->screen = OL_SCREEN_LIBRARY;
        }
        break;
    }
    return k_none;
}
