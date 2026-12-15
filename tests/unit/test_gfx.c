/* SPDX-License-Identifier: GPL-3.0-only */
#include "gfx/ol_bmp.h"
#include "host_ports.h"
#include "ol_test.h"

OL_TEST(ol_band_clip)
{
    uint16_t px[14] = {0};
    ol_gfx_band_t b = {px+1, 4, 17, 3};
    ol_gfx_fill_rect(&b, -3, 10, 5, 9, 7);
    ol_gfx_hline(&b, 3, 19, 20, 5);
    ol_gfx_fill_rect(&b, -20, 20, 500, 300, 9);
    const uint16_t expected[] = {0, 7,7,0,0, 7,7,0,0, 0,0,0,5, 0};
    OL_CHECK(!memcmp(px, expected, sizeof px));
    ol_gfx_progress_bar(&b, 0, 18, 4, 1, UINT32_MAX/2+1, UINT32_MAX, 8, 3);
    OL_CHECK(px[5] == 3 && px[6] == 3 && px[7] == 8 && px[8] == 8);
}

OL_TEST(ol_utf8)
{
    uint16_t px[32*8] = {0}, expected[32*8] = {0};
    ol_gfx_band_t b = {px, 32, 0, 8}, ref = {expected, 32, 0, 8};
    OL_CHECK_EQ_INT(ol_gfx_text_width("Été🌹", 2), 64);
    ol_gfx_draw_text(&b, 0, 0, "é🌹", 1, 32, 1);
    /* Première ligne de é = 0x38, dernière = 0. */
    for (int i = 0; i < 8; i++) OL_CHECK_EQ_INT(px[i], i >= 3 && i <= 5);
    ol_gfx_draw_text(&ref, 0, 0, "é?", 1, 32, 1);
    OL_CHECK(!memcmp(px, expected, sizeof px));
    memset(px, 0, sizeof px);
    memset(expected, 0, sizeof expected);
    ol_gfx_draw_text(&b, 0, 0, "Été à Paris", 1, 32, 7);
    ol_gfx_draw_text(&ref, 0, 0, "É...", 1, 32, 7);
    OL_CHECK(!memcmp(px, expected, sizeof px));
}

typedef struct {
    uint8_t bytes[84];
    size_t size;
} ol_memory_t;

static int ol_read(void *ctx, const char *path, uint32_t off, void *buf, size_t len, size_t *n)
{
    ol_memory_t *m = ctx;
    (void)path;
    *n = off < m->size ? m->size-off : 0;
    if (*n > len) *n = len;
    if (*n) memcpy(buf, m->bytes+off, *n);
    return OL_OK;
}

OL_TEST(ol_bmp_formats)
{
    /* 3 × 2, deux octets de bourrage à droite. */
    ol_memory_t m = {{'B','M',82, [10]=66,[14]=40,[18]=3,[22]=2,[26]=1,[28]=16,[30]=3,
                      [34]=16,[55]=0xf8,[58]=0xe0,[59]=7,[62]=31,
                      [66]=4,0,5,0,6,0,99,99,1,0,2,0,3,0,99,99}, 82};
    ol_fs_port_t fs = {.ctx=&m, .read_at=ol_read};
    ol_bmp_t bmp;
    OL_CHECK_EQ_INT(ol_bmp_open(&bmp, &fs, "test"), OL_OK);
    uint16_t px[6] = {0};
    ol_gfx_band_t b = {px, 3, 0, 2};
    OL_CHECK_EQ_INT(ol_bmp_draw(&bmp, &b, 0, 0, 1), OL_OK);
    for (int i = 0; i < 6; i++) OL_CHECK_EQ_INT(px[i], i+1);
    memset(m.bytes+22, 255, 4);
    m.bytes[22] = 254;
    OL_CHECK_EQ_INT(ol_bmp_open(&bmp, &fs, "test"), OL_OK);
    OL_CHECK_EQ_INT(ol_bmp_draw(&bmp, &b, 0, 0, 2), OL_OK);
    OL_CHECK(px[0] == 4 && px[1] == 6);
    /* Chaque champ structurel altéré doit être détecté. */
    const unsigned fields[] = {0,2,6,10,14,19,24,26,28,30,34,46,50,54,58,62};
    for (size_t i = 0; i < OL_ARRAY_SIZE(fields); i++) {
        m.bytes[fields[i]] ^= 2;
        OL_CHECK_EQ_INT(ol_bmp_open(&bmp, &fs, "test"), OL_ERR_FORMAT);
        m.bytes[fields[i]] ^= 2;
    }
    m.size = 81;
    OL_CHECK_EQ_INT(ol_bmp_open(&bmp, &fs, "test"), OL_ERR_FORMAT);
    m.size = 75;
    OL_CHECK_EQ_INT(ol_bmp_draw(&bmp, &b, 0, 0, 1), OL_ERR_FORMAT);
    m.size = 30;
    OL_CHECK_EQ_INT(ol_bmp_open(&bmp, &fs, "test"), OL_ERR_FORMAT);
}

OL_TEST(ol_partial_file)
{
    host_fs_t host;
    ol_fs_port_t fs = host_fs_port(&host, OL_FIXTURES_DIR "/sdcard");
    const char *path = "/audiobooks/alice-merveilles/cover.bmp";
    uint8_t buf[8];
    size_t n;
    OL_CHECK_EQ_INT(fs.read_at(fs.ctx, path, 1, buf, 1, &n), OL_OK);
    OL_CHECK(n == 1 && buf[0] == 'M');
    OL_CHECK_EQ_INT(fs.read_at(fs.ctx, path, 153665, buf, sizeof buf, &n), OL_OK);
    OL_CHECK_EQ_INT(n, 1);
    OL_CHECK_EQ_INT(fs.read_at(fs.ctx, path, UINT32_MAX, buf, sizeof buf, &n), OL_OK);
    OL_CHECK_EQ_INT(n, 0);
    OL_CHECK_EQ_INT(fs.read_at(fs.ctx, "/absent", 0, buf, sizeof buf, &n), OL_ERR_NOT_FOUND);
}

int main(void) { return OL_RUN(ol_band_clip, ol_utf8, ol_bmp_formats, ol_partial_file); }
