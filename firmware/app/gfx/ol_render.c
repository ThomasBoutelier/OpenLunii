/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_render.h"

#include <stdio.h>
#include <string.h>
#include "ol_bmp.h"

#define OL_NAVY OL_RGB565(18,34,52)
#define OL_TEAL OL_RGB565(13,93,105)
#define OL_GOLD OL_RGB565(255,208,90)
#define OL_WHITE OL_RGB565(255,255,255)

static void ol_label(ol_gfx_band_t *b, int x, int y, const char *s, unsigned scale)
{
    ol_gfx_draw_text(b, x, y, s, scale, 320 - x - 8, OL_WHITE);
}

static void ol_cover(ol_gfx_band_t *b, const ol_book_summary_t *book, const ol_bmp_t *bmp, int step)
{
    unsigned hash = 0;
    for (const char *p = book->id; *p; ++p) hash = hash * 31u + (unsigned char)*p;
    uint16_t color = OL_RGB565(38 + (hash & 63), 40 + ((hash >> 8) & 63), 72 + ((hash >> 16) & 63));
    int w = 320 / step, h = 240 / step;
    ol_gfx_fill_rect(b, 0, 0, w, h, color);
    if (bmp && ol_bmp_draw(bmp, b, 0, 0, step) == OL_OK) return;
    /* Deux initiales du titre, en conservant les octets UTF-8 du caractère. */
    char initials[9] = {0};
    size_t n = 0;
    const char *p = book->title;
    for (int i = 0; i < 2; i++) {
        p += strspn(p, " ");
        if (!*p) break;
        initials[n++] = *p++;
        while (((unsigned char)*p & 0xc0) == 0x80 && n < 8) initials[n++] = *p++;
        p += strcspn(p, " ");
        if (n >= 8) break;
    }
    ol_label(b, (w - (int)ol_gfx_text_width(initials, 4)) / 2, h / 2 - 22, initials, 4);
}

static void ol_library_view(ol_gfx_band_t *b, const ol_app_t *a, const ol_book_summary_t *book,
                            const ol_bmp_t *bmp)
{
    if (!book) {
        ol_label(b, 24, 84, "Aucun livre", 3);
        ol_label(b, 24, 130, "/audiobooks", 2);
        return;
    }
    ol_cover(b, book, bmp, 1);
    ol_gfx_fill_rect(b, 0, 165, 320, 75, OL_NAVY);
    ol_label(b, 10, 174, book->title, 2);
    ol_label(b, 10, 198, book->author, 2);
    if (ol_progress_get(&a->progress, book->id)) {
        ol_gfx_fill_rect(b, 8, 8, 146, 30, OL_TEAL);
        ol_label(b, 17, 15, "En cours", 2);
    }
    int pitch = a->library.count > 30 ? 4 : 10;
    int start = (320 - pitch * a->library.count) / 2;
    for (int i = 0; i < a->library.count; i++) {
        bool selected = i == ol_app_ui(a)->library_sel;
        ol_gfx_fill_rect(b, start + pitch*i, selected ? 222 : 225, pitch-2, selected ? 9 : 3,
                         selected ? OL_GOLD : OL_WHITE);
    }
}

static void ol_time(char *dst, size_t cap, uint32_t ms)
{
    unsigned long s = ms / 1000;
    if (s >= 3600) snprintf(dst, cap, "%lu:%02lu:%02lu", s/3600, s/60%60, s%60);
    else snprintf(dst, cap, "%lu:%02lu", s/60, s%60);
}

static void ol_player_view(ol_gfx_band_t *b, const ol_app_t *a, const ol_book_summary_t *book,
                           const ol_bmp_t *bmp, uint32_t pos, uint32_t now)
{
    char line[64], elapsed[16], total[16];
    const ol_chapter_t *ch = &a->book.chapters[a->player.chapter];
    ol_cover(b, book, bmp, 2);
    if (a->player.state == OL_PLAYER_PLAYING) {
        for (int i = 0; i < 28; i++)
            ol_gfx_hline(b, 177, 14+i, i < 14 ? 2*i+1 : 2*(27-i)+1, OL_GOLD);
    } else {
        ol_gfx_fill_rect(b, 177, 14, 8, 28, OL_GOLD);
        ol_gfx_fill_rect(b, 191, 14, 8, 28, OL_GOLD);
    }
    snprintf(line, sizeof line, "Vol. %u", a->volume);
    ol_label(b, 168, 54, line, 2);
    if (a->sleep.active) {
        ol_time(elapsed, sizeof elapsed, ol_sleep_timer_remaining_ms(&a->sleep, now));
        snprintf(line, sizeof line, "Dodo %s", elapsed);
        ol_label(b, 168, 82, line, 1);
    }
    if (a->low_battery) ol_label(b, 168, 102, "Batterie faible", 1);
    ol_label(b, 10, 128, book->title, 2);
    snprintf(line, sizeof line, "Chapitre %u/%u", a->player.chapter+1, a->book.chapter_count);
    ol_label(b, 10, 151, line, 2);
    ol_label(b, 10, 175, ch->title, 2);
    ol_gfx_progress_bar(b, 10, 199, 300, 10, pos, ch->duration_ms, OL_TEAL, OL_GOLD);
    ol_time(elapsed, sizeof elapsed, pos);
    ol_time(total, sizeof total, ch->duration_ms);
    snprintf(line, sizeof line, "%s / %s", elapsed, total);
    const char *status = a->player.state == OL_PLAYER_ERROR ? "Erreur audio" : line;
    ol_label(b, 10, 216, status, ol_gfx_text_width(status, 2) <= 302 ? 2 : 1);
}

static void ol_chapters_view(ol_gfx_band_t *b, const ol_app_t *a)
{
    ol_label(b, 12, 12, "Chapitres", 3);
    int first = ol_app_ui(a)->chapter_sel - 2;
    if (first > a->book.chapter_count - 5) first = a->book.chapter_count - 5;
    if (first < 0) first = 0;
    for (int i = first; i < first+5 && i < a->book.chapter_count; i++) {
        int y = 44 + (i-first)*38;
        if (i == ol_app_ui(a)->chapter_sel) ol_gfx_fill_rect(b, 4, y, 312, 34, OL_TEAL);
        if (i == a->player.chapter) ol_gfx_fill_rect(b, 8, y+8, 6, 18, OL_GOLD);
        ol_label(b, 20, y+9, a->book.chapters[i].title, 2);
    }
}

void ol_render_settings(void *state, ol_sys_t *a, ol_gfx_band_t *b)
{
    const ol_settings_state_t *settings = state;
    ol_gfx_fill_rect(b, 0, b->y0, b->w, b->h, OL_NAVY);
    ol_label(b, 12, 12, "Réglages", 3);
    for (int i = 0; i < OL_SETTING_COUNT; i++) {
        char value[24];
        int y = 42 + 64*i;
        if (i == settings->ui.settings_sel) ol_gfx_fill_rect(b, 4, y, 312, 60, OL_TEAL);
        ol_label(b, 16, y+10, i == OL_SETTING_SLEEP_TIMER ? "Minuterie" : i == OL_SETTING_VOLUME ? "Volume" : "Pas de la molette", 2);
        if (i == OL_SETTING_SEEK_STEP) snprintf(value, sizeof value, "%lu s", (unsigned long)a->seek_step_ms/1000);
        else if (i == OL_SETTING_VOLUME) snprintf(value, sizeof value, "%u %%", a->volume);
        else if (a->sleep.active) snprintf(value, sizeof value, "%u min", a->sleep.minutes);
        else strcpy(value, "Arrêt");
        ol_label(b, 16, y+34, value, 2);
    }
}

void ol_render_audiobooks(void *state, ol_sys_t *sys, ol_gfx_band_t *band)
{
    ol_audiobooks_state_t *app = state;
    const ol_book_summary_t *book = ol_app_selected_book(sys);
    if (app->ui.screen == OL_SCREEN_PLAYER && sys->current_book >= 0)
        book = &sys->library.books[sys->current_book];

    if (band->y0 == 0) {
        app->has_cover = book && app->ui.screen != OL_SCREEN_CHAPTERS && book->cover[0] &&
            !strchr(book->cover, '/') &&
            ol_library_path(app->cover_path, sizeof app->cover_path, book->id, book->cover) == OL_OK &&
            ol_bmp_open(&app->cover, &sys->ports.fs, app->cover_path) == OL_OK;
        if (app->ui.screen == OL_SCREEN_PLAYER)
            app->frame_position = ol_player_position_ms(&sys->player);
    }
    const ol_bmp_t *cover = app->has_cover ? &app->cover : NULL;
    ol_gfx_fill_rect(band, 0, band->y0, band->w, band->h, OL_NAVY);
    switch (app->ui.screen) {
    case OL_SCREEN_LIBRARY: ol_library_view(band, sys, book, cover); break;
    case OL_SCREEN_PLAYER:
        if (book) ol_player_view(band, sys, book, cover, app->frame_position, sys->now_ms);
        break;
    case OL_SCREEN_CHAPTERS: ol_chapters_view(band, sys); break;
    case OL_SCREEN_SETTINGS: break;
    }
}

int ol_render_frame(ol_sys_t *sys, ol_gfx_band_t *band,
                    void (*flush)(void *, const ol_gfx_band_t *), void *user)
{
    if (!sys || !band || !band->px || band->w != 320 || band->h <= 0 || !flush) return OL_ERR_ARG;
    if (!sys->foreground || !sys->foreground->render) return OL_ERR_STATE;
    ol_gfx_band_t b = *band;
    for (b.y0 = 0; b.y0 < 240; b.y0 += b.h) {
        b.h = band->h < 240-b.y0 ? band->h : 240-b.y0;
        sys->foreground->render(&sys->arena, sys, &b);
        flush(user, &b);
    }
    sys->dirty = false;
    return OL_OK;
}
