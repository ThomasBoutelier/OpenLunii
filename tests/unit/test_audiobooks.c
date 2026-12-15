/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_app.h"
#include "host_ports.h"
#include "ol_test.h"

OL_TEST(chapter_selection_survives_settings)
{
    static ol_sys_t sys;
    host_fs_t fs;
    fake_audio_t audio;
    mem_slot_store_t slots;
    mem_slot_store_init(&slots);
    ol_app_ports_t ports = {host_fs_port(&fs, OL_FIXTURES_DIR "/sdcard"),
                            mem_slot_store_port(&slots), fake_audio_port(&audio)};
    OL_CHECK_EQ_INT(ol_app_init(&sys, &ports, 0), OL_OK);
    OL_CHECK_EQ_INT(ol_audiobooks_app.state_size, sizeof sys.arena);
    ol_sys_handle_event(&sys, OL_EVT_WHEEL_CW, 0);
    ol_sys_handle_event(&sys, OL_EVT_OK, 0);
    ol_sys_handle_event(&sys, OL_EVT_OK, 0);
    ol_sys_handle_event(&sys, OL_EVT_WHEEL_CW, 0);
    ol_sys_handle_event(&sys, OL_EVT_HOME_LONG, 0);
    OL_CHECK(sys.foreground == &ol_settings_app && sys.player.state == OL_PLAYER_PLAYING);
    fake_audio_advance(&audio, 1000, sys.book.chapters[0].duration_ms);
    ol_sys_tick(&sys, 1000);
    ol_sys_handle_event(&sys, OL_EVT_PAUSE, 1000);
    OL_CHECK(sys.foreground == &ol_audiobooks_app && sys.player.state == OL_PLAYER_PLAYING);
    OL_CHECK_EQ_INT(ol_player_position_ms(&sys.player), 1000);
    OL_CHECK_EQ_INT(ol_app_ui(&sys)->screen, OL_SCREEN_CHAPTERS);
    OL_CHECK_EQ_INT(ol_app_ui(&sys)->library_sel, 1);
    OL_CHECK_EQ_INT(ol_app_ui(&sys)->chapter_sel, 1);
}

int main(void) { return OL_RUN(chapter_selection_survives_settings); }
