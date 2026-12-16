/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_ili9341_seq.c
 * @brief ILI9341 initialization and window command sequence builder.
 */
#include "ol_ili9341_seq.h"

bool ol_ili9341_window_is_valid(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    if (x0 > x1 || x1 >= OL_ILI9341_WIDTH) {
        return false;
    }
    if (y0 > y1 || y1 >= OL_ILI9341_HEIGHT) {
        return false;
    }
    return true;
}

size_t ol_ili9341_build_init_madctl(ol_ili9341_cmd_t *out, size_t max_cmds, uint8_t madctl)
{
    if (out == NULL || max_cmds < OL_ILI9341_INIT_CMD_COUNT) {
        return 0;
    }

    /* 1. Software reset: 0x01 (delay 120 ms) */
    out[0].cmd = OL_ILI9341_CMD_SWRESET;
    out[0].len = 0;
    out[0].delay_ms = 120;
    for (size_t j = 0; j < OL_ILI9341_MAX_DATA; j++) {
        out[0].data[j] = 0;
    }

    /* 2. Sleep out: 0x11 (delay 120 ms) */
    out[1].cmd = OL_ILI9341_CMD_SLPOUT;
    out[1].len = 0;
    out[1].delay_ms = 120;
    for (size_t j = 0; j < OL_ILI9341_MAX_DATA; j++) {
        out[1].data[j] = 0;
    }

    /* 3. Pixel format: 0x3A = 0x55 (16 bpp) */
    out[2].cmd = OL_ILI9341_CMD_COLMOD;
    out[2].len = 1;
    out[2].data[0] = OL_ILI9341_COLMOD_16BPP;
    out[2].delay_ms = 0;
    for (size_t j = 1; j < OL_ILI9341_MAX_DATA; j++) {
        out[2].data[j] = 0;
    }

    /* 4. Memory access control: 0x36 with landscape parameter */
    out[3].cmd = OL_ILI9341_CMD_MADCTL;
    out[3].len = 1;
    out[3].data[0] = madctl;
    out[3].delay_ms = 0;
    for (size_t j = 1; j < OL_ILI9341_MAX_DATA; j++) {
        out[3].data[j] = 0;
    }

    /* 5. Display on: 0x29 */
    out[4].cmd = OL_ILI9341_CMD_DISPON;
    out[4].len = 0;
    out[4].delay_ms = 0;
    for (size_t j = 0; j < OL_ILI9341_MAX_DATA; j++) {
        out[4].data[j] = 0;
    }

    return OL_ILI9341_INIT_CMD_COUNT;
}

size_t ol_ili9341_build_init(ol_ili9341_cmd_t *out, size_t max_cmds)
{
    return ol_ili9341_build_init_madctl(out, max_cmds, OL_ILI9341_MADCTL_LANDSCAPE);
}

size_t ol_ili9341_build_window(ol_ili9341_cmd_t *out, size_t max_cmds,
                               uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    if (out == NULL || max_cmds < OL_ILI9341_WINDOW_CMD_COUNT) {
        return 0;
    }
    if (!ol_ili9341_window_is_valid(x0, y0, x1, y1)) {
        return 0;
    }

    /* 1. CASET (0x2A): column start/end big-endian */
    out[0].cmd = OL_ILI9341_CMD_CASET;
    out[0].len = 4;
    out[0].data[0] = (uint8_t)(x0 >> 8);
    out[0].data[1] = (uint8_t)(x0 & 0xFFu);
    out[0].data[2] = (uint8_t)(x1 >> 8);
    out[0].data[3] = (uint8_t)(x1 & 0xFFu);
    out[0].delay_ms = 0;
    for (size_t j = 4; j < OL_ILI9341_MAX_DATA; j++) {
        out[0].data[j] = 0;
    }

    /* 2. PASET (0x2B): page start/end big-endian */
    out[1].cmd = OL_ILI9341_CMD_PASET;
    out[1].len = 4;
    out[1].data[0] = (uint8_t)(y0 >> 8);
    out[1].data[1] = (uint8_t)(y0 & 0xFFu);
    out[1].data[2] = (uint8_t)(y1 >> 8);
    out[1].data[3] = (uint8_t)(y1 & 0xFFu);
    out[1].delay_ms = 0;
    for (size_t j = 4; j < OL_ILI9341_MAX_DATA; j++) {
        out[1].data[j] = 0;
    }

    /* 3. RAMWR (0x2C): memory write */
    out[2].cmd = OL_ILI9341_CMD_RAMWR;
    out[2].len = 0;
    out[2].delay_ms = 0;
    for (size_t j = 0; j < OL_ILI9341_MAX_DATA; j++) {
        out[2].data[j] = 0;
    }

    return OL_ILI9341_WINDOW_CMD_COUNT;
}
