/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_bmp.h"

static uint16_t ol_le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t ol_le32(const uint8_t *p)
{
    return ol_le16(p) | ((uint32_t)ol_le16(p + 2) << 16);
}

int ol_bmp_open(ol_bmp_t *bmp, const ol_fs_port_t *fs, const char *path)
{
    uint8_t header[66];
    size_t n;
    if (!bmp || !fs || !fs->read_at || !path) return OL_ERR_ARG;
    int r = fs->read_at(fs->ctx, path, 0, header, sizeof header, &n);
    if (r != OL_OK) return r;
    if (n != sizeof header || header[0] != 'B' || header[1] != 'M' ||
        ol_le32(header + 6) != 0 || ol_le32(header + 10) != sizeof header ||
        ol_le32(header + 14) != 40 || ol_le16(header + 26) != 1 ||
        ol_le16(header + 28) != 16 || ol_le32(header + 30) != 3 ||
        ol_le32(header + 46) || ol_le32(header + 50) ||
        ol_le32(header + 54) != 0xf800 || ol_le32(header + 58) != 0x07e0 ||
        ol_le32(header + 62) != 0x001f) return OL_ERR_FORMAT;

    uint32_t w = ol_le32(header + 18), h = ol_le32(header + 22);
    bool top_down = (h >> 31) != 0;
    if (top_down) h = 0u - h;
    if (!w || w > 320 || !h || h > 240) return OL_ERR_FORMAT;
    uint32_t stride = (2 * w + 3u) & ~3u;
    uint32_t end = sizeof header + h * stride;
    if (ol_le32(header + 2) != end || ol_le32(header + 34) != h * stride) return OL_ERR_FORMAT;
    uint8_t tail[2];
    r = fs->read_at(fs->ctx, path, end - 1, tail, sizeof tail, &n);
    if (r != OL_OK) return r;
    if (n != 1) return OL_ERR_FORMAT;
    *bmp = (ol_bmp_t){fs, path, w, h, stride, top_down};
    return OL_OK;
}

int ol_bmp_draw(const ol_bmp_t *bmp, ol_gfx_band_t *band, int16_t x, int16_t y, unsigned step)
{
    if (!bmp || !band || !band->px || step < 1 || step > 320) return OL_ERR_ARG;
    uint8_t row[640];
    for (int dy = band->y0; dy < band->y0 + band->h; dy++) {
        if (dy < y) continue;
        unsigned sy = (unsigned)(dy - y) * step;
        if (sy >= bmp->h) break;
        unsigned file_row = bmp->top_down ? sy : bmp->h - 1u - sy;
        size_t n;
        int r = bmp->fs->read_at(bmp->fs->ctx, bmp->path, 66u + file_row * bmp->stride,
                                 row, bmp->w * 2u, &n);
        if (r != OL_OK) return r;
        if (n != bmp->w * 2u) return OL_ERR_FORMAT;
        int dx = x;
        for (unsigned sx = 0; sx < bmp->w && dx < band->w; sx += step, dx++) {
            if (dx >= 0) band->px[(size_t)(dy - band->y0) * band->w + dx] = ol_le16(row + 2 * sx);
        }
    }
    return OL_OK;
}
