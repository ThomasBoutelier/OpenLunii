/* SPDX-License-Identifier: GPL-3.0-only */
#include "gfx/ol_render.h"
#include "host_ports.h"
#include "ol_test.h"

#define OL_GUARD 0xa59c
static uint16_t ol_storage[320*240+2], ol_reference[320*240];
static ol_app_t ol_app;
typedef struct { int next, height; bool reference; } ol_capture_t;

static void ol_capture(void *ctx, const ol_gfx_band_t *b)
{
    ol_capture_t *c = ctx;
    OL_CHECK(b->px == ol_storage+1 && b->w == 320 && b->y0 == c->next);
    OL_CHECK_EQ_INT(b->h, c->height < 240-c->next ? c->height : 240-c->next);
    size_t size = 320u*b->h;
    OL_CHECK(ol_storage[0] == OL_GUARD && ol_storage[size+1] == OL_GUARD);
    uint16_t *dst = ol_reference+320*b->y0;
    if (c->reference) memcpy(dst, b->px, size*sizeof(*dst));
    else OL_CHECK(!memcmp(dst, b->px, size*sizeof(*dst)));
    c->next += b->h;
    /* Pose aussi la sentinelle de la dernière bande partielle. */
    for (size_t i = 0; i < size+2; i++) ol_storage[i] = OL_GUARD;
}

static void ol_compare(void)
{
    const int heights[] = {240, 1, 16, 19};
    for (unsigned i = 0; i < OL_ARRAY_SIZE(heights); i++) {
        ol_capture_t c = {0, heights[i], i == 0};
        size_t end = 320u*c.height+1;
        for (size_t j = 0; j <= end; j++) ol_storage[j] = OL_GUARD;
        ol_gfx_band_t b = {ol_storage+1, 320, 0, c.height};
        OL_CHECK_EQ_INT(ol_render_frame(&ol_app, &b, ol_capture, &c), OL_OK);
        OL_CHECK(!ol_app.dirty);
        OL_CHECK_EQ_INT(c.next, 240);
    }
    OL_CHECK(memcmp(ol_reference, ol_reference+320*12, 320*220*sizeof(uint16_t)) != 0);
}

OL_TEST(ol_screen_bands)
{
    fake_audio_t audio;
    host_fs_t host;
    mem_slot_store_t store;
    mem_slot_store_init(&store);
    ol_app_ports_t ports = {host_fs_port(&host, OL_FIXTURES_DIR "/sdcard"),
                            mem_slot_store_port(&store), fake_audio_port(&audio)};
    OL_CHECK_EQ_INT(ol_app_init(&ol_app, &ports, 0), OL_OK);
    ol_compare();
    /* Pixel de mire de la fixture RGB565 (coin supérieur gauche). */
    uint8_t pixel[2];
    size_t n;
    OL_CHECK_EQ_INT(ports.fs.read_at(&host, "/audiobooks/alice-merveilles/cover.bmp",
                                     66+239*640, pixel, 2, &n), OL_OK);
    OL_CHECK_EQ_INT(ol_reference[0], pixel[0] + (pixel[1]<<8));
    ol_app_handle_event(&ol_app, OL_EVT_WHEEL_CW, 0);
    ol_compare(); /* couverture absente */
    ol_app_handle_event(&ol_app, OL_EVT_OK, 0);
    ol_app_handle_event(&ol_app, OL_EVT_PAUSE_LONG, 0);
    ol_app_volume_event(&ol_app, 120);
    OL_CHECK_EQ_INT(ol_app.volume, 100);
    ol_app_volume_event(&ol_app, -1);
    OL_CHECK_EQ_INT(ol_app.volume, 0);
    ol_app_power_event(&ol_app, OL_POWER_LOW_BATTERY, 100);
    OL_CHECK(ol_app.low_battery && ol_app.player.state == OL_PLAYER_PAUSED);
    OL_CHECK_EQ_INT(ol_app_ui(&ol_app)->screen, OL_SCREEN_PLAYER);
    ol_compare();
    ol_app_power_event(&ol_app, OL_POWER_BATTERY_OK, 100);
    OL_CHECK(!ol_app.low_battery);
    ol_app_handle_event(&ol_app, OL_EVT_OK, 100);
    OL_CHECK_EQ_INT(ol_app_ui(&ol_app)->screen, OL_SCREEN_CHAPTERS);
    ol_compare();
    ol_app_handle_event(&ol_app, OL_EVT_HOME_LONG, 100);
    OL_CHECK_EQ_INT(ol_app_ui(&ol_app)->screen, OL_SCREEN_SETTINGS);
    ol_compare();
    ol_app_handle_event(&ol_app, OL_EVT_HOME, 100);
    ol_app_handle_event(&ol_app, OL_EVT_HOME, 100);
    ol_app_handle_event(&ol_app, OL_EVT_HOME, 100);
    OL_CHECK_EQ_INT(ol_app_ui(&ol_app)->screen, OL_SCREEN_LIBRARY);
    ol_app.library.count = 0;
    ol_compare();
}
int main(void) { return OL_RUN(ol_screen_bands); }
