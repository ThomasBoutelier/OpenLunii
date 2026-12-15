/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_ili9341_seq.h
 * @brief Command builder for ILI9341 display controller initialization and window setup.
 *
 * Builds command records {cmd, len, data[<=15], delay_ms} in caller-provided buffers.
 * Does not perform any direct SPI or hardware operations.
 *
 * Memory Access Control (MADCTL, register 0x36) bit definitions:
 * - Bit 7 (MY,  0x80): Row Address Order (0 = top-to-bottom, 1 = bottom-to-top)
 * - Bit 6 (MX,  0x40): Column Address Order (0 = left-to-right, 1 = right-to-left)
 * - Bit 5 (MV,  0x20): Row / Column Exchange (0 = normal portrait, 1 = landscape)
 * - Bit 4 (ML,  0x10): Vertical Refresh Order (0 = top-to-bottom, 1 = bottom-to-top)
 * - Bit 3 (BGR, 0x08): RGB-BGR Order (0 = RGB panel, 1 = BGR panel)
 * - Bit 2 (MH,  0x04): Horizontal Refresh Order (0 = left-to-right, 1 = right-to-left)
 *
 * For landscape 320x240 orientation on Lunii V2:
 * - MV (0x20) exchanges 240x320 portrait into 320x240 landscape.
 * - MX (0x40) orients column 0 on the left.
 * - BGR (0x08) selects BGR color filter layout (matches official Lunii V2 hardware).
 * Total: MV | MX | BGR = 0x20 | 0x40 | 0x08 = 0x68.
 */
#ifndef OL_ILI9341_SEQ_H
#define OL_ILI9341_SEQ_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Display resolution in landscape orientation. */
#define OL_ILI9341_WIDTH  320u
#define OL_ILI9341_HEIGHT 240u

/** Maximum parameter payload bytes per command record. */
#define OL_ILI9341_MAX_DATA 15u

/** ILI9341 command codes. */
#define OL_ILI9341_CMD_SWRESET 0x01u /**< Software reset. */
#define OL_ILI9341_CMD_SLPOUT  0x11u /**< Sleep out. */
#define OL_ILI9341_CMD_DISPON  0x29u /**< Display on. */
#define OL_ILI9341_CMD_CASET   0x2Au /**< Column address set. */
#define OL_ILI9341_CMD_PASET   0x2Bu /**< Page address set. */
#define OL_ILI9341_CMD_RAMWR   0x2Cu /**< Memory write. */
#define OL_ILI9341_CMD_MADCTL  0x36u /**< Memory access control. */
#define OL_ILI9341_CMD_COLMOD  0x3Au /**< Pixel format set. */

/** Pixel format for 16 bpp (RGB565). */
#define OL_ILI9341_COLMOD_16BPP 0x55u

/** MADCTL bit masks. */
#define OL_ILI9341_MADCTL_MY  0x80u /**< Row address order. */
#define OL_ILI9341_MADCTL_MX  0x40u /**< Column address order. */
#define OL_ILI9341_MADCTL_MV  0x20u /**< Row/Column exchange (landscape). */
#define OL_ILI9341_MADCTL_ML  0x10u /**< Vertical refresh order. */
#define OL_ILI9341_MADCTL_BGR 0x08u /**< Color filter order (1 = BGR). */
#define OL_ILI9341_MADCTL_MH  0x04u /**< Horizontal refresh order. */

/** Standard landscape 320x240 orientation (MV | MX | BGR = 0x68). */
#define OL_ILI9341_MADCTL_LANDSCAPE \
    ((uint8_t)(OL_ILI9341_MADCTL_MV | OL_ILI9341_MADCTL_MX | OL_ILI9341_MADCTL_BGR))

/** Number of commands generated for initialization. */
#define OL_ILI9341_INIT_CMD_COUNT 5u

/** Number of commands generated for window setup. */
#define OL_ILI9341_WINDOW_CMD_COUNT 3u

/**
 * @brief Representation of an ILI9341 SPI command transfer.
 */
typedef struct {
    uint8_t cmd;                       /**< Command byte sent with D/C low. */
    uint8_t len;                       /**< Number of data bytes in payload (0..15). */
    uint8_t data[OL_ILI9341_MAX_DATA]; /**< Data payload sent with D/C high. */
    uint16_t delay_ms;                 /**< Delay in milliseconds required after transfer. */
} ol_ili9341_cmd_t;

/**
 * @brief Validate coordinates for a 320x240 landscape window.
 *
 * Checks that 0 <= x0 <= x1 < 320 and 0 <= y0 <= y1 < 240.
 *
 * @param x0 Column start (0..319).
 * @param y0 Row start (0..239).
 * @param x1 Column end (0..319).
 * @param y1 Row end (0..239).
 * @return true if window coordinates are within screen boundaries, false otherwise.
 */
bool ol_ili9341_window_is_valid(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);

/**
 * @brief Build ILI9341 initialization commands with custom MADCTL.
 *
 * Sequence:
 * 1. 0x01 SWRESET (delay 120 ms)
 * 2. 0x11 SLPOUT  (delay 120 ms)
 * 3. 0x3A COLMOD  (0x55, 16 bpp)
 * 4. 0x36 MADCTL  (custom value parameter)
 * 5. 0x29 DISPON  (display on)
 *
 * @param out      Output array of command records.
 * @param max_cmds Capacity of the output array (must be >= 5).
 * @param madctl   Value for the 0x36 MADCTL register.
 * @return Number of commands written (5 on success, 0 on error).
 */
size_t ol_ili9341_build_init_madctl(ol_ili9341_cmd_t *out, size_t max_cmds, uint8_t madctl);

/**
 * @brief Build standard ILI9341 initialization commands for landscape 320x240.
 *
 * Uses OL_ILI9341_MADCTL_LANDSCAPE (0x68).
 *
 * @param out      Output array of command records.
 * @param max_cmds Capacity of the output array (must be >= 5).
 * @return Number of commands written (5 on success, 0 on error).
 */
size_t ol_ili9341_build_init(ol_ili9341_cmd_t *out, size_t max_cmds);

/**
 * @brief Build ILI9341 window commands for pixel streaming.
 *
 * Sequence:
 * 1. 0x2A CASET (column start/end big-endian)
 * 2. 0x2B PASET (page start/end big-endian)
 * 3. 0x2C RAMWR (memory write)
 *
 * @param out      Output array of command records.
 * @param max_cmds Capacity of the output array (must be >= 3).
 * @param x0       Column start coordinate (0..319).
 * @param y0       Row start coordinate (0..239).
 * @param x1       Column end coordinate (0..319).
 * @param y1       Row end coordinate (0..239).
 * @return Number of commands written (3 on success, 0 if coordinates are out of range or buffer is too small).
 */
size_t ol_ili9341_build_window(ol_ili9341_cmd_t *out, size_t max_cmds,
                               uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);

/* Convenience aliases */
#define ol_ili9341_seq_init_madctl ol_ili9341_build_init_madctl
#define ol_ili9341_seq_init        ol_ili9341_build_init
#define ol_ili9341_seq_window      ol_ili9341_build_window

#endif /* OL_ILI9341_SEQ_H */
