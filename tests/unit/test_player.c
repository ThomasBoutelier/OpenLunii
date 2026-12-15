/* SPDX-License-Identifier: GPL-3.0-only */
#include "host_ports.h"
#include "ol_test.h"
#include "player/ol_player.h"

static ol_book_t book;
static fake_audio_t fa;
static ol_player_t pl;

typedef struct {
    int calls;
    uint16_t chapter;
    uint32_t pos;
    ol_save_reason_t reason;
} saves_t;
static saves_t sv;

static void on_save(void *user, const char *id, uint16_t ch, uint32_t pos, ol_save_reason_t r)
{
    (void)user;
    (void)id;
    sv.calls++;
    sv.chapter = ch;
    sv.pos = pos;
    sv.reason = r;
}

/* Livre de 3 chapitres : 60 s, 90 s, 30 s. */
static void setup(void)
{
    memset(&book, 0, sizeof book);
    strcpy(book.id, "livre");
    strcpy(book.title, "Livre");
    book.chapter_count = 3;
    const uint32_t d[3] = {60000, 90000, 30000};
    uint32_t acc = 0;
    for (int i = 0; i < 3; i++) {
        snprintf(book.chapters[i].file, sizeof book.chapters[i].file, "%03d.mp3", i + 1);
        book.chapters[i].duration_ms = d[i];
        book.chapters[i].start_ms = acc;
        acc += d[i];
    }
    book.duration_ms = acc;
    memset(&sv, 0, sizeof sv);
    ol_player_init(&pl, fake_audio_port(&fa), on_save, NULL);
}

OL_TEST(initial_state_and_play_requires_book)
{
    setup();
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_EMPTY);
    OL_CHECK_EQ_INT(ol_player_play(&pl), OL_ERR_STATE);
}

OL_TEST(load_resumes_at_saved_position)
{
    setup();
    OL_CHECK_EQ_INT(ol_player_load(&pl, &book, 1, 4000), OL_OK);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_PAUSED);
    OL_CHECK_EQ_INT(ol_player_play(&pl), OL_OK);
    OL_CHECK_EQ_STR(fa.path, "/audiobooks/livre/002.mp3");
    OL_CHECK_EQ_INT(fa.pos_ms, 4000);
    OL_CHECK(fa.playing);
    OL_CHECK_EQ_INT(ol_player_absolute_ms(&pl), 64000);
}

OL_TEST(load_clamps_inconsistent_progress)
{
    setup();
    ol_player_load(&pl, &book, 7, 1234); /* chapitre inexistant */
    OL_CHECK_EQ_INT(pl.chapter, 0);
    OL_CHECK_EQ_INT(ol_player_position_ms(&pl), 0);
    ol_player_load(&pl, &book, 2, 999999); /* au-delà de la durée */
    OL_CHECK_EQ_INT(ol_player_position_ms(&pl), 30000);
}

OL_TEST(pause_resume_saves_position)
{
    setup();
    ol_player_load(&pl, &book, 0, 0);
    ol_player_play(&pl);
    fake_audio_advance(&fa, 12000, 60000);
    ol_player_toggle(&pl);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_PAUSED);
    OL_CHECK_EQ_INT(sv.reason, OL_SAVE_PAUSE);
    OL_CHECK_EQ_INT(sv.pos, 12000);
    OL_CHECK(!fa.playing);
    unsigned opens = fa.open_calls;
    ol_player_toggle(&pl);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_PLAYING);
    OL_CHECK_EQ_INT(fa.open_calls, opens); /* reprise sans réouverture */
    OL_CHECK_EQ_INT(fa.pos_ms, 12000);
}

OL_TEST(seek_within_and_across_chapters)
{
    setup();
    ol_player_load(&pl, &book, 0, 50000);
    ol_player_play(&pl);
    ol_player_seek_relative(&pl, 30000); /* 80 s absolu -> chapitre 2, 20 s */
    OL_CHECK_EQ_INT(pl.chapter, 1);
    OL_CHECK_EQ_INT(fa.pos_ms, 20000);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_PLAYING);
    OL_CHECK_EQ_INT(sv.reason, OL_SAVE_SEEK);
    ol_player_seek_relative(&pl, -30000); /* 50 s -> chapitre 1 */
    OL_CHECK_EQ_INT(pl.chapter, 0);
    OL_CHECK_EQ_INT(fa.pos_ms, 50000);
    ol_player_seek_relative(&pl, -999999); /* borné au début */
    OL_CHECK_EQ_INT(ol_player_absolute_ms(&pl), 0);
}

OL_TEST(seek_while_paused_stays_paused)
{
    setup();
    ol_player_load(&pl, &book, 0, 0);
    ol_player_seek_relative(&pl, 30000);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_PAUSED);
    OL_CHECK_EQ_INT(ol_player_position_ms(&pl), 30000);
    OL_CHECK(!fa.playing);
}

OL_TEST(seek_past_end_finishes)
{
    setup();
    ol_player_load(&pl, &book, 2, 20000);
    ol_player_play(&pl);
    ol_player_seek_relative(&pl, 30000);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_FINISHED);
    OL_CHECK_EQ_INT(sv.reason, OL_SAVE_FINISHED);
    OL_CHECK(!fa.playing);
    /* Retour arrière depuis la fin : redevient lisible. */
    ol_player_seek_relative(&pl, -10000);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_PAUSED);
    OL_CHECK_EQ_INT(ol_player_position_ms(&pl), 20000);
}

OL_TEST(end_of_file_advances_chapter_then_finishes)
{
    setup();
    ol_player_load(&pl, &book, 1, 85000);
    ol_player_play(&pl);
    OL_CHECK(fake_audio_advance(&fa, 10000, 90000));
    ol_player_on_audio_event(&pl, OL_AUDIO_EVT_END_OF_FILE);
    OL_CHECK_EQ_INT(pl.chapter, 2);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_PLAYING);
    OL_CHECK_EQ_STR(fa.path, "/audiobooks/livre/003.mp3");
    OL_CHECK_EQ_INT(fa.pos_ms, 0);
    OL_CHECK_EQ_INT(sv.reason, OL_SAVE_CHAPTER);
    ol_player_on_audio_event(&pl, OL_AUDIO_EVT_END_OF_FILE);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_FINISHED);
    /* Lecture après la fin : recommence au début. */
    ol_player_play(&pl);
    OL_CHECK_EQ_INT(pl.chapter, 0);
    OL_CHECK_EQ_STR(fa.path, "/audiobooks/livre/001.mp3");
}

OL_TEST(chapter_navigation)
{
    setup();
    ol_player_load(&pl, &book, 0, 0);
    OL_CHECK_EQ_INT(ol_player_next_chapter(&pl), OL_OK);
    OL_CHECK_EQ_INT(pl.chapter, 1);
    OL_CHECK_EQ_INT(ol_player_goto_chapter(&pl, 2), OL_OK);
    OL_CHECK_EQ_INT(ol_player_next_chapter(&pl), OL_ERR_ARG); /* dernier */
    OL_CHECK_EQ_INT(ol_player_goto_chapter(&pl, 3), OL_ERR_ARG);
    /* Précédent : < 3 s -> chapitre précédent ; > 3 s -> début du chapitre. */
    ol_player_prev_chapter(&pl);
    OL_CHECK_EQ_INT(pl.chapter, 1);
    ol_player_play(&pl);
    fake_audio_advance(&fa, 5000, 90000);
    ol_player_prev_chapter(&pl);
    OL_CHECK_EQ_INT(pl.chapter, 1);
    OL_CHECK_EQ_INT(fa.pos_ms, 0);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_PLAYING);
}

OL_TEST(open_error_then_retry)
{
    setup();
    ol_player_load(&pl, &book, 0, 1000);
    fa.fail_open = OL_ERR_NOT_FOUND;
    OL_CHECK_EQ_INT(ol_player_play(&pl), OL_ERR_NOT_FOUND);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_ERROR);
    OL_CHECK_EQ_INT(pl.last_error, OL_ERR_NOT_FOUND);
    fa.fail_open = 0; /* ex. carte SD réinsérée */
    OL_CHECK_EQ_INT(ol_player_play(&pl), OL_OK);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_PLAYING);
    OL_CHECK_EQ_INT(fa.pos_ms, 1000);
}

OL_TEST(decode_error_keeps_position)
{
    setup();
    ol_player_load(&pl, &book, 1, 0);
    ol_player_play(&pl);
    fake_audio_advance(&fa, 7000, 90000);
    ol_player_on_audio_event(&pl, OL_AUDIO_EVT_DECODE_ERROR);
    OL_CHECK_EQ_INT(pl.state, OL_PLAYER_ERROR);
    OL_CHECK_EQ_INT(pl.last_error, OL_ERR_FORMAT);
    OL_CHECK_EQ_INT(ol_player_position_ms(&pl), 7000);
    OL_CHECK_EQ_INT(sv.pos, 7000);
    OL_CHECK(!fa.open);
}

OL_TEST(periodic_notification_only_when_playing)
{
    setup();
    ol_player_load(&pl, &book, 0, 0);
    ol_player_tick(&pl);
    OL_CHECK_EQ_INT(sv.calls, 0);
    ol_player_play(&pl);
    ol_player_tick(&pl);
    OL_CHECK_EQ_INT(sv.calls, 1);
    OL_CHECK_EQ_INT(sv.reason, OL_SAVE_PERIODIC);
}

OL_TEST(sleep_timer_cycle_and_expiry)
{
    ol_sleep_timer_t t = {0};
    OL_CHECK_EQ_INT(ol_sleep_timer_next_value(0), 15);
    OL_CHECK_EQ_INT(ol_sleep_timer_next_value(60), 0);
    ol_sleep_timer_set(&t, 1000, 15);
    OL_CHECK(!ol_sleep_timer_expired(&t, 1000 + 15 * 60000 - 1));
    OL_CHECK_EQ_INT(ol_sleep_timer_remaining_ms(&t, 1000), 15 * 60000);
    OL_CHECK(ol_sleep_timer_expired(&t, 1000 + 15 * 60000));
    OL_CHECK(!ol_sleep_timer_expired(&t, 1000 + 16 * 60000)); /* une seule fois */
    ol_sleep_timer_set(&t, 0, 0);
    OL_CHECK(!t.active);
}

int main(void)
{
    return OL_RUN(initial_state_and_play_requires_book, load_resumes_at_saved_position,
                  load_clamps_inconsistent_progress, pause_resume_saves_position,
                  seek_within_and_across_chapters, seek_while_paused_stays_paused,
                  seek_past_end_finishes, end_of_file_advances_chapter_then_finishes,
                  chapter_navigation, open_error_then_retry, decode_error_keeps_position,
                  periodic_notification_only_when_playing, sleep_timer_cycle_and_expiry);
}
