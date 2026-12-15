/* SPDX-License-Identifier: GPL-3.0-only */
#include "sdl_audio.h"
#include "ol_test.h"

static void ol_check_playback(bool mute)
{
    ol_sdl_audio_t audio = {.root = OL_FIXTURES_DIR "/audio", .mute = mute, .volume = 65};
    ol_audio_port_t port = ol_sdl_audio_port(&audio);
    const char *path = "/sine1k_5s_cbr64.mp3";
    OL_CHECK_EQ_INT(port.open(&audio, "/absent", 0), OL_ERR_IO);
    int r = port.open(&audio, path, 0);
    OL_CHECK_EQ_INT(r, OL_OK);
    if (r != OL_OK) return;
    OL_CHECK((audio.device == 0) == mute);
    OL_CHECK_EQ_INT(port.position_ms(&audio), 0);
    port.start(&audio);
    ol_audio_event_t event;
    OL_CHECK(!ol_sdl_audio_update(&audio, &event));
    SDL_Delay(50);
    OL_CHECK(!ol_sdl_audio_update(&audio, &event));
    port.pause(&audio);
    uint32_t pos = port.position_ms(&audio);
    OL_CHECK(pos > 0);
    SDL_Delay(20);
    OL_CHECK_EQ_INT(port.position_ms(&audio), pos);
    /* Le lecteur utilise open(start_ms) pour les sauts et la reprise. */
    r = port.open(&audio, path, 4700);
    OL_CHECK_EQ_INT(r, OL_OK);
    if (r != OL_OK) return;
    OL_CHECK_EQ_INT(port.position_ms(&audio), 4700);
    port.start(&audio);
    uint32_t start = SDL_GetTicks();
    bool end = false;
    while (!end && SDL_GetTicks()-start < 3000) {
        end = ol_sdl_audio_update(&audio, &event);
        SDL_Delay(5);
    }
    OL_CHECK(end && event == OL_AUDIO_EVT_END_OF_FILE);
    OL_CHECK_EQ_INT(port.position_ms(&audio), ol_mp3_position_ms(&audio.mp3));
    OL_CHECK(port.position_ms(&audio) > 4800);
    port.stop(&audio);
}
OL_TEST(ol_audio_queue) { ol_check_playback(false); }
OL_TEST(ol_audio_silent) { ol_check_playback(true); }

int main(void)
{
    if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER)) return 1;
    int r = OL_RUN(ol_audio_queue, ol_audio_silent);
    SDL_Quit();
    return r;
}
