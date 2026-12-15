/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_sys.h"

#include <string.h>

static const ol_app_desc_t *const ol_apps[] = {&ol_audiobooks_app, &ol_settings_app};

const ol_app_desc_t *ol_sys_find_app(const ol_sys_t *sys, const char *id)
{
    if (!id) return NULL;
    for (size_t i = 0; i < OL_ARRAY_SIZE(ol_apps); ++i) {
        const ol_app_desc_t *app = ol_apps[i];
        if ((app->required_caps & sys->caps) == app->required_caps && strcmp(id, app->id) == 0)
            return app;
    }
    return NULL;
}

int ol_sys_switch(ol_sys_t *sys, const char *id)
{
    const ol_app_desc_t *next = ol_sys_find_app(sys, id);
    if (!next) return OL_ERR_NOT_FOUND;
    if (next->state_size > sizeof sys->arena) return OL_ERR_FULL;
    const ol_app_desc_t *old = sys->foreground;
    if (old == next) return OL_OK;
    if (old && old->suspend) old->suspend(&sys->arena, sys);
    if (old && old->close) old->close(&sys->arena, sys);
    sys->foreground = NULL;
    memset(&sys->arena, 0, sizeof sys->arena);
    int status = next->init(&sys->arena, sys);
    sys->dirty = true;
    if (status != OL_OK) return status;
    sys->foreground = next;
    if (next->activate) next->activate(&sys->arena, sys);
    return OL_OK;
}

/* ADR 0005: explicit events (pause, seek, chapter change, sleep timer, low
 * battery, shutdown) are written immediately; periodic saves and retries
 * after a failed write are limited to one attempt per interval. */
static void ol_commit(ol_sys_t *sys, bool explicit_save)
{
    if (!sys->progress.dirty) return;
    if (!explicit_save && sys->now_ms - sys->last_attempt_ms < OL_AUTOSAVE_INTERVAL_MS) return;
    sys->last_attempt_ms = sys->now_ms;
    sys->write_attempted = true;
    if (ol_progress_commit(&sys->progress) == OL_OK) sys->save_count++;
}

static void ol_on_progress(void *user, const char *id, uint16_t chapter, uint32_t position,
                           ol_save_reason_t reason)
{
    ol_sys_t *sys = user;
    ol_progress_set(&sys->progress, id, chapter, position);
    ol_commit(sys, reason != OL_SAVE_PERIODIC);
}

int ol_sys_init(ol_sys_t *sys, const ol_app_ports_t *ports, uint32_t now_ms, uint32_t caps)
{
    memset(sys, 0, sizeof *sys);
    sys->ports = *ports;
    sys->caps = caps;
    sys->volume = 75;
    sys->now_ms = sys->last_attempt_ms = now_ms;
    sys->current_book = -1;
    sys->seek_step_ms = 30000u;
    ol_player_init(&sys->player, ports->audio, ol_on_progress, sys);
    (void)ol_progress_load(&sys->progress, ports->progress_store);
    return ol_sys_switch(sys, "audiobooks");
}

void ol_sys_cycle_sleep(ol_sys_t *sys)
{
    ol_sleep_timer_set(&sys->sleep, sys->now_ms, ol_sleep_timer_next_value(sys->sleep.minutes));
    sys->dirty = true;
}

void ol_sys_handle_event(ol_sys_t *sys, ol_event_t evt, uint32_t now_ms)
{
    sys->now_ms = now_ms;
    if (evt == OL_EVT_HOME_LONG) {
        (void)ol_sys_switch(sys, "settings");
    } else if (evt == OL_EVT_PAUSE_LONG && sys->current_book >= 0) {
        ol_sys_cycle_sleep(sys);
    } else if (sys->foreground && sys->foreground->event &&
               sys->foreground->event(&sys->arena, sys, evt)) {
        sys->dirty = true;
    }
}

void ol_sys_tick(ol_sys_t *sys, uint32_t now_ms)
{
    if (sys->now_ms != now_ms && (sys->player.state == OL_PLAYER_PLAYING || sys->sleep.active))
        sys->dirty = true;
    sys->now_ms = now_ms;
    if (ol_sleep_timer_expired(&sys->sleep, now_ms)) {
        ol_player_pause(&sys->player);
        sys->dirty = true;
    }
    ol_player_tick(&sys->player);
    ol_commit(sys, false);
    if (sys->foreground && sys->foreground->update)
        sys->foreground->update(&sys->arena, sys, now_ms);
}

void ol_sys_volume_event(ol_sys_t *sys, int percent)
{
    uint8_t volume = (uint8_t)(percent < 0 ? 0 : percent > 100 ? 100 : percent);
    if (volume != sys->volume) sys->dirty = true;
    sys->volume = volume;
}

void ol_sys_audio_event(ol_sys_t *sys, ol_audio_event_t evt, uint32_t now_ms)
{
    sys->now_ms = now_ms;
    ol_player_on_audio_event(&sys->player, evt);
    sys->dirty = true;
}

void ol_sys_power_event(ol_sys_t *sys, ol_power_event_t evt, uint32_t now_ms)
{
    sys->now_ms = now_ms;
    sys->dirty = true;
    if (evt == OL_POWER_BATTERY_OK) {
        sys->low_battery = false;
        return;
    }
    if (evt == OL_POWER_LOW_BATTERY) sys->low_battery = true;
    if (sys->player.state == OL_PLAYER_PLAYING) {
        ol_player_pause(&sys->player);
    } else if (sys->player.book) {
        ol_progress_set(&sys->progress, sys->book.id, ol_player_chapter(&sys->player),
                        ol_player_position_ms(&sys->player));
    }
    ol_commit(sys, true);
}
