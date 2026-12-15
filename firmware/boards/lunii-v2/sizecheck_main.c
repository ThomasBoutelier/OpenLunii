/* SPDX-License-Identifier: GPL-3.0-only */
/* Link-time measurement only. Never load this image on a device. */
#include "audio/ol_mp3.h"
#include "gfx/ol_render.h"
#include "net/ol_abs.h"
#include "net/ol_http.h"

#define OL_DMA __attribute__((used, aligned(32), section(".ol_dma_buf")))
#define OL_BULK __attribute__((used, section(".ol_bulk")))

static ol_buttons_t ol_buttons OL_BULK;
static ol_wheel_t ol_wheel OL_BULK;
static ol_gfx_band_t ol_band OL_BULK;
static ol_app_t ol_app OL_BULK;
static ol_abs_t ol_abs OL_BULK;
static ol_abs_queue_t ol_queue OL_BULK;
static ol_http_parser_t ol_http OL_BULK;
static ol_mp3_t ol_decoder OL_BULK;
static int16_t ol_stereo_frame[OL_MP3_MAX_SAMPLES_PER_FRAME] OL_BULK;
static uint16_t ol_dac[2][1152] OL_DMA;
static uint16_t ol_pixels[20][OL_SCREEN_WIDTH] OL_DMA;
static uint8_t ol_sd[4][512] OL_DMA;
/* R0.15 estimate for a volume and two open files, each with a sector window. */
static uint8_t ol_fatfs[3][600] OL_BULK;

static int ol_empty_dir(void *ctx, const char *path, ol_fs_dir_cb cb, void *user)
{
    (void)ctx;
    (void)path;
    (void)cb;
    (void)user;
    return OL_OK;
}

static int ol_empty_slot(void *ctx, unsigned slot, void *buf, size_t len, size_t *out_len)
{
    (void)ctx;
    (void)slot;
    (void)buf;
    (void)len;
    *out_len = 0;
    return OL_ERR_NOT_FOUND;
}

static int ol_read_at(void *ctx, const char *path, uint32_t offset, void *buf, size_t len,
                      size_t *out_len)
{
    (void)ctx;
    (void)path;
    (void)offset;
    (void)buf;
    (void)len;
    *out_len = 0;
    return OL_ERR_NOT_FOUND;
}

static int ol_read_file(void *ctx, const char *path, void *buf, size_t len, size_t *out_len)
{
    return ol_read_at(ctx, path, 0, buf, len, out_len);
}

static int ol_write_slot(void *ctx, unsigned slot, const void *buf, size_t len)
{
    (void)ctx;
    (void)slot;
    (void)buf;
    (void)len;
    return OL_ERR_IO;
}

static int ol_audio_open(void *ctx, const char *path, uint32_t start_ms)
{
    (void)ctx;
    (void)path;
    (void)start_ms;
    return OL_ERR_NOT_FOUND;
}

static void ol_audio_idle(void *ctx)
{
    (void)ctx;
}

static uint32_t ol_audio_position(void *ctx)
{
    (void)ctx;
    return 0;
}

int main(void)
{
    static const ol_app_ports_t ports = {
        .fs = {.ctx = ol_fatfs, .read_file = ol_read_file, .list_dir = ol_empty_dir,
               .read_at = ol_read_at},
        .progress_store = {.read = ol_empty_slot, .write = ol_write_slot},
        .audio = {.ctx = &ol_decoder, .open = ol_audio_open, .start = ol_audio_idle,
                  .pause = ol_audio_idle, .stop = ol_audio_idle, .position_ms = ol_audio_position},
    };
    return ol_app_init(&ol_app, &ports, 0);
}
