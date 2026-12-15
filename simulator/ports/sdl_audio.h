/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_SDL_AUDIO_H
#define OL_SDL_AUDIO_H

#include <SDL.h>
#include <stdio.h>
#include "audio/ol_mp3.h"
#include "player/ol_player.h"

/* Le fil de l'interface alimente la file SDL et possède seul le décodeur. */
typedef struct {
    const char *root;
    bool mute, playing, ended;
    unsigned volume;
    FILE *file;
    SDL_AudioDeviceID device;
    ol_mp3_t mp3;
    uint64_t consumed;
    uint32_t last_tick, fraction;
} ol_sdl_audio_t;

ol_audio_port_t ol_sdl_audio_port(ol_sdl_audio_t *audio);
bool ol_sdl_audio_update(ol_sdl_audio_t *audio, ol_audio_event_t *event);
#endif
