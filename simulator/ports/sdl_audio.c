/* SPDX-License-Identifier: GPL-3.0-only */
#include "sdl_audio.h"

static int32_t ol_audio_read(void *ctx, uint8_t *buf, size_t len)
{
    FILE *f = ctx;
    size_t n = fread(buf, 1, len, f);
    return ferror(f) ? -1 : (int32_t)n;
}

static int ol_audio_seek(void *ctx, uint32_t offset)
{
    return fseeko(ctx, (off_t)offset, SEEK_SET);
}

static void ol_audio_stop(void *ctx)
{
    ol_sdl_audio_t *a = ctx;
    if (a->device) SDL_CloseAudioDevice(a->device);
    if (a->file) fclose(a->file);
    a->file = NULL;
    a->device = 0;
    a->playing = false;
}

static int ol_audio_open(void *ctx, const char *path, uint32_t start_ms)
{
    ol_sdl_audio_t *a = ctx;
    char full[1024];
    ol_audio_stop(a);
    if (snprintf(full, sizeof full, "%s%s", a->root, path) >= (int)sizeof full) return OL_ERR_FULL;
    a->file = fopen(full, "rb");
    if (!a->file) return OL_ERR_IO;
    ol_mp3_stream_t stream = {a->file, ol_audio_read, ol_audio_seek};
    int r = ol_mp3_open(&a->mp3, stream);
    if (r == OL_OK && start_ms) r = ol_mp3_seek_ms(&a->mp3, start_ms);
    if (r != OL_OK) {
        ol_audio_stop(a);
        return r;
    }
    SDL_AudioSpec want = {0};
    want.freq = (int)a->mp3.sample_rate;
    want.channels = a->mp3.channels;
    want.format = AUDIO_S16SYS;
    want.samples = 512;
    if (!a->mute) {
        a->device = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
        if (!a->device) fprintf(stderr, "Lecture silencieuse : %s\n", SDL_GetError());
    }
    a->consumed = a->mp3.samples_played;
    a->fraction = 0;
    a->ended = false;
    return OL_OK;
}

static void ol_audio_start(void *ctx)
{
    ol_sdl_audio_t *a = ctx;
    a->playing = true;
    a->last_tick = SDL_GetTicks();
    if (a->device) SDL_PauseAudioDevice(a->device, 0);
}

static void ol_audio_pause(void *ctx)
{
    ol_sdl_audio_t *a = ctx;
    if (a->device) SDL_PauseAudioDevice(a->device, 1);
    a->playing = false;
}

static uint64_t ol_consumed(const ol_sdl_audio_t *a)
{
    if (!a->device) return a->consumed;
    uint32_t bytes = SDL_GetQueuedAudioSize(a->device);
    return a->mp3.samples_played - bytes / (2u * a->mp3.channels);
}

static uint32_t ol_audio_position(void *ctx)
{
    ol_sdl_audio_t *a = ctx;
    return (uint32_t)(ol_consumed(a) * 1000 / a->mp3.sample_rate);
}

ol_audio_port_t ol_sdl_audio_port(ol_sdl_audio_t *a)
{
    return (ol_audio_port_t){a, ol_audio_open, ol_audio_start, ol_audio_pause, ol_audio_stop,
                             ol_audio_position};
}

bool ol_sdl_audio_update(ol_sdl_audio_t *a, ol_audio_event_t *event)
{
    if (!a->playing) return false;
    uint64_t target = ol_consumed(a);
    if (a->device) {
        target += a->mp3.sample_rate / 10u;
    } else {
        /* Même décodage sans périphérique. L'horloge consomme les échantillons. */
        uint32_t tick = SDL_GetTicks();
        uint64_t ticks = (uint64_t)(tick - a->last_tick) * a->mp3.sample_rate + a->fraction;
        a->fraction = ticks % 1000u;
        a->last_tick = tick;
        target += ticks / 1000u;
    }
    while (!a->ended && a->mp3.samples_played < target) {
        int16_t pcm[OL_MP3_MAX_SAMPLES_PER_FRAME];
        int n;
        int r = ol_mp3_decode(&a->mp3, pcm, &n);
        if (r != OL_OK) {
            *event = r == OL_ERR_IO ? OL_AUDIO_EVT_IO_ERROR : OL_AUDIO_EVT_DECODE_ERROR;
            return true;
        }
        a->ended = n == 0;
        if (n && a->device) {
            int count = n * a->mp3.channels;
            for (int i = 0; i < count; i++) pcm[i] = (int16_t)((int)pcm[i] * (int)a->volume / 100);
            if (SDL_QueueAudio(a->device, pcm, (Uint32)count * sizeof(*pcm)) != 0) {
                *event = OL_AUDIO_EVT_IO_ERROR;
                return true;
            }
        }
    }
    if (!a->device) a->consumed = target < a->mp3.samples_played ? target : a->mp3.samples_played;
    *event = OL_AUDIO_EVT_END_OF_FILE;
    return a->ended && ol_consumed(a) == a->mp3.samples_played;
}
