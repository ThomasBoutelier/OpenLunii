/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Simulateur OpenLunii en terminal (première version, sans graphisme).
 *
 * Fait tourner la logique applicative réelle (firmware/app) sur un
 * répertoire jouant le rôle de carte SD, avec un audio simulé. Le rendu est
 * textuel : il décrit ce que l'écran 320x240 afficherait.
 *
 * Usage : openlunii_sim <racine-sd>
 * Commandes (une ou plusieurs lettres par ligne, puis Entrée) :
 *   a / d   molette anti-horaire / horaire
 *   o / O   OK court / long
 *   p / P   pause court / long (minuterie)
 *   h / H   maison court / long (réglages)
 *   t       avancer le temps de 10 s       T  avancer de 5 min
 *   x       coupure d'alimentation brutale (redémarrage, RAM perdue)
 *   b       batterie faible                 q  quitter
 */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "host_ports.h"
#include "ol_app.h"

static ol_app_t app;
static host_fs_t hfs;
static file_slot_store_t slots;
static fake_audio_t fa;
static uint32_t now;
static char sd_root[512];

static void boot(void)
{
    char sys[600];
    snprintf(sys, sizeof sys, "%s/system", sd_root);
    mkdir(sys, 0755);
    ol_app_ports_t ports = {
        host_fs_port(&hfs, sd_root),
        file_slot_store_port(&slots, sys),
        fake_audio_port(&fa),
    };
    int r = ol_app_init(&app, &ports, now);
    printf("[démarrage] %u livre(s), %u rejeté(s), code %d\n", app.library.count,
           app.library.rejected, r);
}

static void fmt_time(char *buf, size_t n, uint32_t ms)
{
    uint32_t s = ms / 1000;
    snprintf(buf, n, "%u:%02u:%02u", s / 3600, (s / 60) % 60, s % 60);
}

static void render(void)
{
    char a[16], b[16];
    printf("\n┌──────────── écran : %s ────────────\n", ol_screen_name(ol_app_ui(&app)->screen));
    switch (ol_app_ui(&app)->screen) {
    case OL_SCREEN_LIBRARY:
        if (app.library.count == 0) {
            printf("│ (aucun livre dans /audiobooks)\n");
            break;
        }
        {
            const ol_book_summary_t *s = &app.library.books[ol_app_ui(&app)->library_sel];
            const ol_progress_entry_t *e = ol_progress_get(&app.progress, s->id);
            fmt_time(a, sizeof a, s->duration_ms);
            printf("│ [couverture] %s\n│ %s — %s\n│ livre %u/%u%s\n", s->id, s->title,
                   s->author, ol_app_ui(&app)->library_sel + 1, app.library.count,
                   e ? "  (en cours)" : "");
            printf("│ durée %s, %u chapitre(s)\n", a, s->chapter_count);
        }
        break;
    case OL_SCREEN_PLAYER:
    case OL_SCREEN_CHAPTERS: {
        if (app.current_book < 0) break;
        const ol_chapter_t *ch = &app.book.chapters[app.player.chapter];
        fmt_time(a, sizeof a, ol_player_absolute_ms(&app.player));
        fmt_time(b, sizeof b, app.book.duration_ms);
        printf("│ %s\n│ ch. %u/%u : %s\n│ %s / %s  [%s]\n", app.book.title,
               app.player.chapter + 1, app.book.chapter_count, ch->title, a, b,
               ol_player_state_name(app.player.state));
        if (app.sleep.active) {
            fmt_time(a, sizeof a, ol_sleep_timer_remaining_ms(&app.sleep, now));
            printf("│ minuterie : %s\n", a);
        }
        if (ol_app_ui(&app)->screen == OL_SCREEN_CHAPTERS) {
            for (int d = -1; d <= 1; d++) {
                int i = (int)ol_app_ui(&app)->chapter_sel + d;
                if (i < 0 || i >= app.book.chapter_count) continue;
                printf("│ %s %u. %s\n", d == 0 ? "▶" : " ", i + 1, app.book.chapters[i].title);
            }
        }
        break;
    }
    case OL_SCREEN_SETTINGS: {
        const char *names[OL_SETTING_COUNT] = {"Minuterie", "Pas molette", "Volume"};
        for (int i = 0; i < OL_SETTING_COUNT; i++) {
            unsigned v = i == OL_SETTING_SLEEP_TIMER ? app.sleep.minutes
                                                     : i == OL_SETTING_VOLUME ? app.volume : (unsigned)(app.seek_step_ms / 1000);
            printf("│ %s %s : %u %s\n", i == ol_app_ui(&app)->settings_sel ? "▶" : " ", names[i], v,
                   i == OL_SETTING_SLEEP_TIMER ? "min" : i == OL_SETTING_VOLUME ? "%" : "s");
        }
        break;
    }
    }
    printf("└── t=%us  écritures progression=%u\n", now / 1000, app.save_count);
}

static void advance(uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 500) {
        now += 500;
        if (app.player.state == OL_PLAYER_PLAYING &&
            fake_audio_advance(&fa, 500, app.book.chapters[app.player.chapter].duration_ms)) {
            ol_app_audio_event(&app, OL_AUDIO_EVT_END_OF_FILE, now);
        }
        ol_app_tick(&app, now);
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage : %s <racine-sd>\n", argv[0]);
        return 2;
    }
    snprintf(sd_root, sizeof sd_root, "%s", argv[1]);
    boot();
    render();
    char line[256];
    while (printf("> "), fflush(stdout), fgets(line, sizeof line, stdin)) {
        for (char *c = line; *c && *c != '\n'; c++) {
            ol_event_t e = OL_EVT_NONE;
            switch (*c) {
            case 'a': e = OL_EVT_WHEEL_CCW; break;
            case 'd': e = OL_EVT_WHEEL_CW; break;
            case 'o': e = OL_EVT_OK; break;
            case 'O': e = OL_EVT_OK_LONG; break;
            case 'p': e = OL_EVT_PAUSE; break;
            case 'P': e = OL_EVT_PAUSE_LONG; break;
            case 'h': e = OL_EVT_HOME; break;
            case 'H': e = OL_EVT_HOME_LONG; break;
            case 't': advance(10000); break;
            case 'T': advance(300000); break;
            case 'x': printf("[coupure d'alimentation]\n"); boot(); break;
            case 'b': ol_app_power_event(&app, OL_POWER_LOW_BATTERY, now); break;
            case 'q': return 0;
            default: break;
            }
            if (e != OL_EVT_NONE) ol_app_handle_event(&app, e, now);
        }
        render();
    }
    return 0;
}
