/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_lcd_ili9341.h
 * @brief STM32F730 ILI9341 LCD display driver over SPI4.
 *
 * Hardware mapping (DOC-D):
 *   Bus:       SPI4 master, 8-bit, mode 0 (CPOL=0, CPHA=0), MSB first, polling.
 *   SCK:       PE12 (AF5)
 *   MOSI:      PE14 (AF5)
 *   CS:        PE15 (active low, GPIO output)
 *   D/C:       PE11 (0 = command, 1 = data, GPIO output)
 *   RESET:     PE13 (active low, GPIO output)
 *   Backlight: PE9  (1 = on, GPIO output)
 *
 * Integration:
 *   Integrates with ol_ili9341_seq for datasheet command records and with
 *   firmware/app/gfx (ol_gfx_band_t) for band-based 320x240 rendering.
 */
#ifndef OL_LCD_ILI9341_H
#define OL_LCD_ILI9341_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ol_common.h"
#include "gfx/ol_gfx.h"
#include "hw/ol_ili9341_seq.h"

/** Display width in landscape orientation. */
#define OL_LCD_WIDTH OL_ILI9341_WIDTH

/** Display height in landscape orientation. */
#define OL_LCD_HEIGHT OL_ILI9341_HEIGHT

/**
 * @brief Initialize GPIOs, SPI4, reset ILI9341, execute init commands and enable backlight.
 *
 * @return OL_OK on success.
 */
ol_status_t ol_lcd_ili9341_init(void);

/**
 * @brief Control the backlight on/off state.
 *
 * @param on true to turn backlight on, false for off.
 */
void ol_lcd_ili9341_set_backlight(bool on);

/**
 * @brief Set drawing window coordinates on the display.
 *
 * @param x0 Left column (0..319).
 * @param y0 Top row (0..239).
 * @param x1 Right column (0..319).
 * @param y1 Bottom row (0..239).
 */
void ol_lcd_ili9341_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);

/**
 * @brief Stream RGB565 pixel data to current window.
 *
 * Each pixel is transmitted as 2 bytes (MSB first) in polling mode.
 *
 * @param pixels Array of 16-bit RGB565 pixel values.
 * @param count  Number of pixels to send.
 */
void ol_lcd_ili9341_push_pixels(const uint16_t *pixels, size_t count);

/**
 * @brief Flush a rendered graphic band directly to the screen.
 *
 * Matches the signature required by ol_render_frame flush callback:
 * void (*flush)(void *user, const ol_gfx_band_t *band);
 *
 * @param user Unused context pointer (can be NULL).
 * @param band Rendered band containing dimensions, row position, and RGB565 pixels.
 */
void ol_lcd_ili9341_flush_band(void *user, const ol_gfx_band_t *band);

/**
 * @brief Display port abstraction connecting hardware driver to graphics engine.
 */
typedef struct {
    void *ctx;
    void (*flush_band)(void *ctx, const ol_gfx_band_t *band);
    void (*set_backlight)(void *ctx, bool on);
} ol_display_port_t;

/**
 * @brief Get display port instance for ILI9341.
 */
ol_display_port_t ol_lcd_ili9341_get_port(void);

#endif /* OL_LCD_ILI9341_H */
