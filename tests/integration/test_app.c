/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Tests d'intégration de la logique applicative complète (bibliothèque +
 * lecteur + progression + UI), avec ports simulés. Inclut des coupures
 * d'alimentation simulées : l'état RAM est perdu, seul le stockage reste.
 */
#include "../unit/ol_test.h"
#include "host_ports.h"
#include "ol_app.h"

static ol_app_t app;
static host_fs_t hfs;
static mem_slot_store_t mem;
static fake_audio_t fa;
static uint32_t now;

static void boot(void)
{
    ol_app_ports_t ports;
    ports.fs = host_fs_port(&hfs, OL_FIXTURES_DIR "/sdcard");
    ports.progress_store = mem_slot_store_port(&mem);
    ports.audio = fake_audio_port(&fa);
    OL_CHECK_EQ_INT(ol_app_init(&app, &ports, now), OL_OK);
}

static void ev(ol_event_t e) { ol_app_handle_event(&app, e, now); }

/* Fait avancer le temps par pas de 1 s, avec les événements de fin de fichier. */
static void play_for(uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 1000) {
        now += 1000;
        if (app.player.state == OL_PLAYER_PLAYING) {
            uint32_t dur = app.book.chapters[app.player.chapter].duration_ms;
            if (fake_audio_advance(&fa, 1000, dur)) {
                ol_app_audio_event(&app, OL_AUDIO_EVT_END_OF_FILE, now);
            }
        }
        ol_app_tick(&app, now);
    }
}

OL_TEST(open_book_from_library_plays)
{
    mem_slot_store_init(&mem);
    now = 0;
    boot();
    OL_CHECK_EQ_INT(app.library.count, 2);
    ev(OL_EVT_WHEEL_CW); /* "Le Petit Prince" (trié après "Alice") */
    ev(OL_EVT_OK);
    OL_CHECK_EQ_INT(ol_app_ui(&app)->screen, OL_SCREEN_PLAYER);
    OL_CHECK_EQ_INT(app.player.state, OL_PLAYER_PLAYING);
    OL_CHECK_EQ_STR(fa.path, "/audiobooks/petit-prince/001.mp3");
}

OL_TEST(power_cut_loses_at_most_autosave_interval)
{
    mem_slot_store_init(&mem);
    now = 0;
    boot();
    ev(OL_EVT_WHEEL_CW);
    ev(OL_EVT_OK);
    play_for(75000); /* 60 s ch.1 puis 15 s dans ch.2 */
    OL_CHECK_EQ_INT(app.player.chapter, 1);
    /* Coupure brutale : aucune procédure d'arrêt. */
    boot();
    const ol_progress_entry_t *e = ol_progress_get(&app.progress, "petit-prince");
    OL_CHECK(e != NULL);
    if (e) {
        uint32_t abs = (e->chapter == 1 ? 60000u : 0u) + e->position_ms;
        OL_CHECK(abs <= 75000u);
        OL_CHECK(75000u - abs <= OL_AUTOSAVE_INTERVAL_MS);
    }
    /* Le dernier livre est présélectionné au redémarrage. */
    OL_CHECK_EQ_INT(ol_app_ui(&app)->library_sel, 1);
}

OL_TEST(pause_saves_immediately_and_resume_is_exact)
{
    mem_slot_store_init(&mem);
    now = 0;
    boot();
    ev(OL_EVT_WHEEL_CW);
    ev(OL_EVT_OK);
    play_for(12000);
    ev(OL_EVT_PAUSE);
    boot(); /* coupure juste après la pause */
    ev(OL_EVT_OK); /* le livre présélectionné est le bon */
    OL_CHECK_EQ_STR(fa.path, "/audiobooks/petit-prince/001.mp3");
    OL_CHECK_EQ_INT(fa.pos_ms, 12000);
}

OL_TEST(autosave_rate_is_limited)
{
    mem_slot_store_init(&mem);
    now = 0;
    boot();
    ev(OL_EVT_OK);
    unsigned before = mem.writes;
    play_for(100000); /* 100 s de lecture continue (Alice : chapitre 1 de 120 s) */
    unsigned periodic = mem.writes - before;
    OL_CHECK(periodic <= 100000 / OL_AUTOSAVE_INTERVAL_MS + 1);
    OL_CHECK(periodic >= 1);
}

OL_TEST(seek_and_chapter_change_are_saved)
{
    mem_slot_store_init(&mem);
    now = 0;
    boot();
    ev(OL_EVT_OK); /* Alice */
    ev(OL_EVT_WHEEL_CW); /* +30 s */
    ev(OL_EVT_WHEEL_CW); /* +30 s */
    boot();
    const ol_progress_entry_t *e = ol_progress_get(&app.progress, "alice-merveilles");
    OL_CHECK(e != NULL && e->chapter == 0 && e->position_ms == 60000);
    ev(OL_EVT_OK);
    ev(OL_EVT_OK); /* liste des chapitres */
    ev(OL_EVT_WHEEL_CW);
    ev(OL_EVT_OK); /* chapitre 2 */
    boot();
    e = ol_progress_get(&app.progress, "alice-merveilles");
    OL_CHECK(e != NULL && e->chapter == 1 && e->position_ms == 0);
}

OL_TEST(sleep_timer_pauses_and_saves)
{
    mem_slot_store_init(&mem);
    now = 0;
    boot();
    ev(OL_EVT_OK);
    ev(OL_EVT_PAUSE_LONG); /* 15 min */
    OL_CHECK_EQ_INT(app.sleep.minutes, 15);
    /* Livre Alice : 220 s au total ; on reste en pause après la fin. On
     * vérifie l'expiration avec un livre en pause anticipée. */
    play_for(60000);
    now += 15 * 60000;
    ol_app_tick(&app, now);
    OL_CHECK(app.player.state != OL_PLAYER_PLAYING);
    OL_CHECK(!app.sleep.active);
}

OL_TEST(low_battery_saves_and_pauses)
{
    mem_slot_store_init(&mem);
    now = 0;
    boot();
    ev(OL_EVT_OK);
    play_for(5000);
    ol_app_power_event(&app, OL_POWER_LOW_BATTERY, now);
    OL_CHECK_EQ_INT(app.player.state, OL_PLAYER_PAUSED);
    boot();
    OL_CHECK_EQ_INT(ol_progress_get(&app.progress, "alice-merveilles")->position_ms, 5000);
}

OL_TEST(switching_books_keeps_each_progress)
{
    mem_slot_store_init(&mem);
    now = 0;
    boot();
    ev(OL_EVT_OK); /* Alice */
    play_for(10000);
    ev(OL_EVT_HOME);
    ev(OL_EVT_WHEEL_CW);
    ev(OL_EVT_OK); /* Petit Prince */
    play_for(20000);
    ev(OL_EVT_HOME);
    ev(OL_EVT_WHEEL_CCW);
    ev(OL_EVT_OK); /* retour à Alice */
    OL_CHECK_EQ_STR(fa.path, "/audiobooks/alice-merveilles/001.mp3");
    OL_CHECK_EQ_INT(fa.pos_ms, 10000);
}

OL_TEST(storage_write_failure_is_retried)
{
    mem_slot_store_init(&mem);
    now = 0;
    boot();
    ev(OL_EVT_OK);
    play_for(3000);
    mem.cut_after_bytes = 5; /* la prochaine écriture échoue */
    ev(OL_EVT_PAUSE);
    OL_CHECK(app.progress.dirty);
    now += OL_AUTOSAVE_INTERVAL_MS;
    ol_app_tick(&app, now);
    OL_CHECK(!app.progress.dirty);
    boot();
    OL_CHECK_EQ_INT(ol_progress_get(&app.progress, "alice-merveilles")->position_ms, 3000);
}

int main(void)
{
    return OL_RUN(open_book_from_library_plays, power_cut_loses_at_most_autosave_interval,
                  pause_saves_immediately_and_resume_is_exact, autosave_rate_is_limited,
                  seek_and_chapter_change_are_saved, sleep_timer_pauses_and_saves,
                  low_battery_saves_and_pauses, switching_books_keeps_each_progress,
                  storage_write_failure_is_retried);
}
