/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_player.h"

#include <string.h>

#include "../library/ol_library.h"

const char *ol_player_state_name(ol_player_state_t s)
{
    switch (s) {
    case OL_PLAYER_EMPTY: return "EMPTY";
    case OL_PLAYER_PAUSED: return "PAUSED";
    case OL_PLAYER_PLAYING: return "PLAYING";
    case OL_PLAYER_FINISHED: return "FINISHED";
    case OL_PLAYER_ERROR: return "ERROR";
    }
    return "?";
}

void ol_player_init(ol_player_t *p, ol_audio_port_t audio, ol_progress_cb cb, void *user)
{
    memset(p, 0, sizeof *p);
    p->audio = audio;
    p->on_progress = cb;
    p->on_progress_user = user;
}

static void notify(ol_player_t *p, ol_save_reason_t reason)
{
    if (p->on_progress != NULL && p->book != NULL) {
        p->on_progress(p->on_progress_user, p->book->id, p->chapter, ol_player_position_ms(p),
                       reason);
    }
}

static void close_file(ol_player_t *p)
{
    if (p->file_open) {
        p->audio.stop(p->audio.ctx);
        p->file_open = false;
    }
}

/* Ouvre le chapitre courant à paused_pos_ms. */
static int open_current(ol_player_t *p)
{
    char path[OL_PATH_MAX];
    close_file(p);
    const ol_chapter_t *ch = &p->book->chapters[p->chapter];
    int r = ol_library_path(path, sizeof path, p->book->id, ch->file);
    if (r == OL_OK) r = p->audio.open(p->audio.ctx, path, p->paused_pos_ms);
    if (r != OL_OK) {
        p->last_error = r;
        p->state = OL_PLAYER_ERROR;
        return r;
    }
    p->file_open = true;
    return OL_OK;
}

int ol_player_load(ol_player_t *p, const ol_book_t *book, uint16_t chapter, uint32_t position_ms)
{
    if (book == NULL || book->chapter_count == 0) return OL_ERR_ARG;
    close_file(p);
    p->book = book;
    p->last_error = OL_OK;
    /* Progression incohérente (livre modifié depuis) : on borne. */
    if (chapter >= book->chapter_count) {
        chapter = 0;
        position_ms = 0;
    }
    if (position_ms > book->chapters[chapter].duration_ms) {
        position_ms = book->chapters[chapter].duration_ms;
    }
    p->chapter = chapter;
    p->paused_pos_ms = position_ms;
    p->state = OL_PLAYER_PAUSED;
    return OL_OK;
}

void ol_player_unload(ol_player_t *p)
{
    if (p->state == OL_PLAYER_PLAYING) ol_player_pause(p);
    close_file(p);
    p->book = NULL;
    p->state = OL_PLAYER_EMPTY;
}

int ol_player_play(ol_player_t *p)
{
    switch (p->state) {
    case OL_PLAYER_EMPTY:
        return OL_ERR_STATE;
    case OL_PLAYER_PLAYING:
        return OL_OK;
    case OL_PLAYER_FINISHED:
        /* Relecture depuis le début. */
        p->chapter = 0;
        p->paused_pos_ms = 0;
        close_file(p);
        break;
    case OL_PLAYER_ERROR:
    case OL_PLAYER_PAUSED:
        break;
    }
    if (!p->file_open) {
        int r = open_current(p);
        if (r != OL_OK) return r;
    }
    p->last_error = OL_OK;
    p->audio.start(p->audio.ctx);
    p->state = OL_PLAYER_PLAYING;
    return OL_OK;
}

void ol_player_pause(ol_player_t *p)
{
    if (p->state != OL_PLAYER_PLAYING) return;
    p->audio.pause(p->audio.ctx);
    p->paused_pos_ms = p->audio.position_ms(p->audio.ctx);
    p->state = OL_PLAYER_PAUSED;
    notify(p, OL_SAVE_PAUSE);
}

int ol_player_toggle(ol_player_t *p)
{
    if (p->state == OL_PLAYER_PLAYING) {
        ol_player_pause(p);
        return OL_OK;
    }
    return ol_player_play(p);
}

uint16_t ol_player_chapter(const ol_player_t *p) { return p->chapter; }

uint32_t ol_player_position_ms(const ol_player_t *p)
{
    if (p->state == OL_PLAYER_PLAYING && p->file_open) {
        return p->audio.position_ms(p->audio.ctx);
    }
    return p->paused_pos_ms;
}

uint32_t ol_player_absolute_ms(const ol_player_t *p)
{
    if (p->book == NULL) return 0;
    return p->book->chapters[p->chapter].start_ms + ol_player_position_ms(p);
}

/* Repositionne (chapitre, offset) en conservant l'état lecture/pause. */
static int reposition(ol_player_t *p, uint16_t chapter, uint32_t offset_ms, ol_save_reason_t why)
{
    bool was_playing = (p->state == OL_PLAYER_PLAYING);
    if (was_playing) p->audio.pause(p->audio.ctx);
    p->chapter = chapter;
    p->paused_pos_ms = offset_ms;
    close_file(p);
    if (p->state == OL_PLAYER_FINISHED || p->state == OL_PLAYER_ERROR) {
        p->state = OL_PLAYER_PAUSED;
    }
    int r = OL_OK;
    if (was_playing) {
        p->state = OL_PLAYER_PAUSED;
        r = ol_player_play(p);
    }
    notify(p, why);
    return r;
}

int ol_player_seek_relative(ol_player_t *p, int32_t delta_ms)
{
    if (p->book == NULL) return OL_ERR_STATE;
    int64_t target = (int64_t)ol_player_absolute_ms(p) + delta_ms;
    if (target < 0) target = 0;
    if (target >= (int64_t)p->book->duration_ms) {
        /* Avancer au-delà de la fin : on se place sur la fin du livre. */
        const ol_chapter_t *last = &p->book->chapters[p->book->chapter_count - 1];
        if (p->state == OL_PLAYER_PLAYING) p->audio.pause(p->audio.ctx);
        close_file(p);
        p->chapter = (uint16_t)(p->book->chapter_count - 1);
        p->paused_pos_ms = last->duration_ms;
        p->state = OL_PLAYER_FINISHED;
        notify(p, OL_SAVE_FINISHED);
        return OL_OK;
    }
    uint16_t ch;
    uint32_t off;
    ol_book_locate(p->book, (uint32_t)target, &ch, &off);
    return reposition(p, ch, off, OL_SAVE_SEEK);
}

int ol_player_goto_chapter(ol_player_t *p, uint16_t chapter)
{
    if (p->book == NULL) return OL_ERR_STATE;
    if (chapter >= p->book->chapter_count) return OL_ERR_ARG;
    return reposition(p, chapter, 0, OL_SAVE_CHAPTER);
}

int ol_player_next_chapter(ol_player_t *p)
{
    if (p->book == NULL) return OL_ERR_STATE;
    if (p->chapter + 1u >= p->book->chapter_count) return OL_ERR_ARG;
    return ol_player_goto_chapter(p, (uint16_t)(p->chapter + 1u));
}

int ol_player_prev_chapter(ol_player_t *p)
{
    if (p->book == NULL) return OL_ERR_STATE;
    if (ol_player_position_ms(p) > OL_PLAYER_PREV_RESTART_MS || p->chapter == 0) {
        return ol_player_goto_chapter(p, p->chapter);
    }
    return ol_player_goto_chapter(p, (uint16_t)(p->chapter - 1u));
}

void ol_player_on_audio_event(ol_player_t *p, ol_audio_event_t evt)
{
    if (p->book == NULL) return;
    switch (evt) {
    case OL_AUDIO_EVT_END_OF_FILE:
        if (p->chapter + 1u < p->book->chapter_count) {
            p->chapter++;
            p->paused_pos_ms = 0;
            close_file(p);
            if (p->state == OL_PLAYER_PLAYING) {
                p->state = OL_PLAYER_PAUSED;
                (void)ol_player_play(p);
            }
            notify(p, OL_SAVE_CHAPTER);
        } else {
            close_file(p);
            p->paused_pos_ms = p->book->chapters[p->chapter].duration_ms;
            p->state = OL_PLAYER_FINISHED;
            notify(p, OL_SAVE_FINISHED);
        }
        break;
    case OL_AUDIO_EVT_DECODE_ERROR:
    case OL_AUDIO_EVT_IO_ERROR:
        if (p->file_open) p->paused_pos_ms = p->audio.position_ms(p->audio.ctx);
        close_file(p);
        p->last_error = (evt == OL_AUDIO_EVT_IO_ERROR) ? OL_ERR_IO : OL_ERR_FORMAT;
        p->state = OL_PLAYER_ERROR;
        notify(p, OL_SAVE_PAUSE);
        break;
    }
}

void ol_player_tick(ol_player_t *p)
{
    if (p->state == OL_PLAYER_PLAYING) notify(p, OL_SAVE_PERIODIC);
}

/* ---- Minuterie d'endormissement -------------------------------------- */

uint16_t ol_sleep_timer_next_value(uint16_t current_minutes)
{
    static const uint16_t k_values[] = {0, 15, 30, 45, 60};
    for (size_t i = 0; i + 1 < OL_ARRAY_SIZE(k_values); i++) {
        if (current_minutes == k_values[i]) return k_values[i + 1];
    }
    return 0;
}

void ol_sleep_timer_set(ol_sleep_timer_t *t, uint32_t now_ms, uint16_t minutes)
{
    t->minutes = minutes;
    t->active = minutes > 0;
    t->deadline_ms = now_ms + (uint32_t)minutes * 60000u;
}

bool ol_sleep_timer_expired(ol_sleep_timer_t *t, uint32_t now_ms)
{
    if (!t->active || (int32_t)(now_ms - t->deadline_ms) < 0) return false;
    t->active = false;
    t->minutes = 0;
    return true;
}

uint32_t ol_sleep_timer_remaining_ms(const ol_sleep_timer_t *t, uint32_t now_ms)
{
    if (!t->active || (int32_t)(now_ms - t->deadline_ms) >= 0) return 0;
    return t->deadline_ms - now_ms;
}
