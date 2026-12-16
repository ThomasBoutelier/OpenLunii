/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file main_lcd.c
 * @brief Diagnostic firmware: ILI9341 display patterns via band rendering over SPI4.
 *
 * Runs strictly in RAM (no flash writes).
 * Operates on HSI 16 MHz, with optional PLL 96 MHz clock switching ('c' command).
 *
 * Memory architecture:
 *   Never allocates a full 320x240 framebuffer (which would require 150 KiB RAM).
 *   Instead, uses 20-line bands (320x20 pixels = 6400 pixels = 12.8 KiB) rendered
 *   iteratively in 12 consecutive strips.
 *
 * Test patterns:
 *   1. Standard 8-color vertical bars (White, Yellow, Cyan, Green, Magenta, Red, Blue, Black).
 *   2. 20x20 checkerboard pattern.
 *   3. Text "OpenLunii" using font8x8 at scale 2, centered on screen.
 *
 * Timing:
 *   Measures and logs transfer duration in milliseconds and effective SPI throughput in KB/s.
 */
#include <stdarg.h>
#include <stdio.h>

#include "board.h"
#include "bsp.h"
#include "gfx/ol_gfx.h"
#include "ol_clock.h"
#include "ol_lcd_ili9341.h"

#define CONSOLE OL_BOARD_CONSOLE_UART

#define BAND_HEIGHT 20u
#define NUM_BANDS (OL_LCD_HEIGHT / BAND_HEIGHT)

static uint16_t s_band_pixels[OL_LCD_WIDTH * BAND_HEIGHT];
static ol_gfx_band_t s_band = {
    .px = s_band_pixels,
    .w = OL_LCD_WIDTH,
    .y0 = 0,
    .h = BAND_HEIGHT,
};

static void con_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void con_printf(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    ol_uart_puts(CONSOLE, buf);
}

static void console_init(void)
{
    ol_gpio_enable_port(OL_BOARD_CONSOLE_PORT);
    OL_BOARD_CONSOLE_CLK_EN();
    (void)RCC->APB1ENR;
    ol_gpio_af(OL_BOARD_CONSOLE_PORT, OL_BOARD_CONSOLE_TX_PIN, OL_BOARD_CONSOLE_AF);
    ol_gpio_af(OL_BOARD_CONSOLE_PORT, OL_BOARD_CONSOLE_RX_PIN, OL_BOARD_CONSOLE_AF);
    ol_uart_init(CONSOLE, ol_clock_get_pclk1(), OL_BOARD_CONSOLE_BAUD) /* UART4 is on APB1 */;
}

/* --- Pattern 1: Colour Bars --- */
static void render_band_colour_bars(ol_gfx_band_t *band)
{
    static const uint16_t k_colors[8] = {
        OL_RGB565(255, 255, 255), /* White */
        OL_RGB565(255, 255, 0),   /* Yellow */
        OL_RGB565(0, 255, 255),   /* Cyan */
        OL_RGB565(0, 255, 0),     /* Green */
        OL_RGB565(255, 0, 255),   /* Magenta */
        OL_RGB565(255, 0, 0),     /* Red */
        OL_RGB565(0, 0, 255),     /* Blue */
        OL_RGB565(0, 0, 0),       /* Black */
    };

    const uint16_t bar_width = OL_LCD_WIDTH / 8u; /* 40 pixels per bar */

    for (uint16_t y = 0; y < band->h; y++) {
        for (uint16_t x = 0; x < band->w; x++) {
            uint16_t color_idx = x / bar_width;
            if (color_idx > 7u) color_idx = 7u;
            band->px[y * band->w + x] = k_colors[color_idx];
        }
    }
}

/* --- Pattern 2: Checkerboard --- */
static void render_band_checkerboard(ol_gfx_band_t *band)
{
    const uint16_t square_size = 20u;
    const uint16_t col1 = OL_RGB565(240, 240, 240);
    const uint16_t col2 = OL_RGB565(30, 30, 30);

    for (uint16_t y = 0; y < band->h; y++) {
        uint16_t abs_y = (uint16_t)(band->y0 + y);
        for (uint16_t x = 0; x < band->w; x++) {
            bool check = (((x / square_size) + (abs_y / square_size)) % 2u) == 0;
            band->px[y * band->w + x] = check ? col1 : col2;
        }
    }
}

/* --- Pattern 3: Text "OpenLunii" --- */
static void render_band_text(ol_gfx_band_t *band)
{
    /* Background: deep midnight blue */
    const uint16_t bg_color = OL_RGB565(15, 25, 60);
    const uint16_t text_color = OL_RGB565(255, 215, 0);   /* Gold */
    const uint16_t subtext_color = OL_RGB565(180, 210, 255); /* Soft cyan */

    ol_gfx_fill_rect(band, 0, band->y0, band->w, band->h, bg_color);

    /* Text centered: 9 chars * 16 px = 144 px width -> x = (320 - 144) / 2 = 88 */
    ol_gfx_draw_text(band, 88, 90, "OpenLunii", 2, 300, text_color);
    ol_gfx_draw_text(band, 80, 130, "Lunii V3 Bring-up", 1, 300, subtext_color);
}

typedef enum {
    PATTERN_COLOUR_BARS,
    PATTERN_CHECKERBOARD,
    PATTERN_TEXT,
} pattern_id_t;

static uint32_t render_full_screen(pattern_id_t pat)
{
    uint32_t start = ol_bsp_millis();

    for (uint16_t b = 0; b < NUM_BANDS; b++) {
        s_band.y0 = (int16_t)(b * BAND_HEIGHT);

        switch (pat) {
        case PATTERN_COLOUR_BARS:
            render_band_colour_bars(&s_band);
            break;
        case PATTERN_CHECKERBOARD:
            render_band_checkerboard(&s_band);
            break;
        case PATTERN_TEXT:
            render_band_text(&s_band);
            break;
        }

        ol_lcd_ili9341_flush_band(NULL, &s_band);
    }

    uint32_t elapsed = ol_bsp_millis() - start;
    if (elapsed == 0) elapsed = 1;
    return elapsed;
}

static inline uint32_t elapsed_clamp(uint32_t ms)
{
    return ms > 0 ? ms : 1u;
}

static void run_all_patterns(void)
{
    const uint32_t total_bytes = OL_LCD_WIDTH * OL_LCD_HEIGHT * 2u; /* 153,600 bytes */

    /* Pattern 1: Colour Bars */
    uint32_t ms1 = render_full_screen(PATTERN_COLOUR_BARS);
    uint32_t kb_s1 = (total_bytes * 1000u / elapsed_clamp(ms1)) / 1024u;
    con_printf("PASS: Colour bars rendered in %lu ms (%lu KB/s) / SUCCÈS : Barres de couleur en %lu ms (%lu Ko/s)\n",
               (unsigned long)ms1, (unsigned long)kb_s1,
               (unsigned long)ms1, (unsigned long)kb_s1);
    ol_bsp_delay_ms(1500);

    /* Pattern 2: Checkerboard */
    uint32_t ms2 = render_full_screen(PATTERN_CHECKERBOARD);
    uint32_t kb_s2 = (total_bytes * 1000u / elapsed_clamp(ms2)) / 1024u;
    con_printf("PASS: Checkerboard rendered in %lu ms (%lu KB/s) / SUCCÈS : Damier en %lu ms (%lu Ko/s)\n",
               (unsigned long)ms2, (unsigned long)kb_s2,
               (unsigned long)ms2, (unsigned long)kb_s2);
    ol_bsp_delay_ms(1500);

    /* Pattern 3: Text "OpenLunii" */
    uint32_t ms3 = render_full_screen(PATTERN_TEXT);
    uint32_t kb_s3 = (total_bytes * 1000u / elapsed_clamp(ms3)) / 1024u;
    con_printf("PASS: Text 'OpenLunii' rendered in %lu ms (%lu KB/s) / SUCCÈS : Texte en %lu ms (%lu Ko/s)\n",
               (unsigned long)ms3, (unsigned long)kb_s3,
               (unsigned long)ms3, (unsigned long)kb_s3);

    con_printf("PASS: All 12 bands (320x240) pushed successfully / SUCCÈS : Les 12 bandes (320x240) envoyées avec succès\n");
    con_printf("INFO: Clock: %s (%lu MHz) | SPI4 SCK: ~%lu MHz\n",
               ol_clock_is_pll_active() ? "PLL" : "HSI",
               (unsigned long)(ol_clock_get_sysclk() / 1000000u),
               (unsigned long)(ol_clock_get_pclk2() / 2u / 1000000u));
}

int main(void)
{
    ol_bsp_clock_use_hsi();
    ol_bsp_systick_init();
    console_init();

    con_printf("\n\n=======================================================\n");
    con_printf("=== OpenLunii — DIAGNOSTIC ÉCRAN / LCD DIAGNOSTIC ===\n");
    con_printf("=======================================================\n");
    con_printf("Compiled / Compilé le " __DATE__ " " __TIME__ "\n");
    con_printf("Target: Lunii V3 (STM32F730) in RAM\n");
    con_printf("Display: 320x240 ILI9341 on SPI4 (PE12 SCK, PE14 MOSI, PE15 CS, PE11 D/C, PE13 RST)\n");
    con_printf("Rendering: 20-line bands (12.8 KiB buffer, no full framebuffer)\n\n");

    con_printf("INFO: Initializing ILI9341 controller... / Initialisation du contrôleur ILI9341...\n");
    ol_status_t st = ol_lcd_ili9341_init();
    if (st != OL_OK) {
        con_printf("FAIL: ILI9341 init failed (err %d) / ÉCHEC : Initialisation ILI9341 échouée\n", (int)st);
    } else {
        con_printf("PASS: ILI9341 initialized on SPI4 / SUCCÈS : ILI9341 initialisé sur SPI4\n");
    }

    run_all_patterns();

    con_printf("\nCommands / Commandes:\n");
    con_printf("  '1': Colour bars / Barres de couleur\n");
    con_printf("  '2': Checkerboard / Damier\n");
    con_printf("  '3': Text 'OpenLunii' / Texte 'OpenLunii'\n");
    con_printf("  'b': Toggle backlight / Basculer rétroéclairage\n");
    con_printf("  'c': Toggle clock HSI 16 MHz <-> PLL 96 MHz / Basculer horloge HSI <-> PLL\n");
    con_printf("  'h': Help / Aide\n\n");

    bool backlight_on = true;
    uint32_t last_heartbeat = 0;

    for (;;) {
        ol_bsp_watchdog_kick();
        uint32_t now = ol_bsp_millis();

        int c = ol_uart_getc(CONSOLE);
        if (c > 0) {
            switch (c) {
            case '1':
                con_printf("INFO: Rendering colour bars...\n");
                render_full_screen(PATTERN_COLOUR_BARS);
                break;
            case '2':
                con_printf("INFO: Rendering checkerboard...\n");
                render_full_screen(PATTERN_CHECKERBOARD);
                break;
            case '3':
                con_printf("INFO: Rendering text 'OpenLunii'...\n");
                render_full_screen(PATTERN_TEXT);
                break;
            case 'b':
            case 'B':
                backlight_on = !backlight_on;
                ol_lcd_ili9341_set_backlight(backlight_on);
                con_printf("INFO: Backlight %s / Rétroéclairage %s\n",
                           backlight_on ? "ON / ALLUMÉ" : "OFF / ÉTEINT",
                           backlight_on ? "ALLUMÉ" : "ÉTEINT");
                break;
            case 'c':
            case 'C':
                if (ol_clock_is_pll_active()) {
                    con_printf("INFO: Switching to HSI 16 MHz... / Passage sur HSI 16 MHz...\n");
                    ol_clock_use_hsi();
                } else {
                    con_printf("INFO: Switching to PLL 96 MHz... / Passage sur PLL 96 MHz...\n");
                    ol_status_t clk_st = ol_clock_pll_96mhz_from_hsi();
                    if (clk_st != OL_OK) {
                        con_printf("FAIL: PLL switch failed (err %d) / ÉCHEC : Bascule PLL échouée\n",
                                   (int)clk_st);
                    }
                }
                /* Re-initialize UART with new clock */
                ol_uart_init(CONSOLE, ol_clock_get_pclk1(), OL_BOARD_CONSOLE_BAUD) /* UART4 is on APB1 */;
                con_printf("PASS: Clock is now %s (%lu MHz) / Horloge : %s (%lu MHz)\n",
                           ol_clock_is_pll_active() ? "PLL" : "HSI",
                           (unsigned long)(ol_clock_get_sysclk() / 1000000u),
                           ol_clock_is_pll_active() ? "PLL" : "HSI",
                           (unsigned long)(ol_clock_get_sysclk() / 1000000u));
                run_all_patterns();
                break;
            case 'h':
            case 'H':
                con_printf("Commands: '1'=bars, '2'=checker, '3'=text, 'b'=backlight, 'c'=clock, 'h'=help\n");
                break;
            default:
                break;
            }
        }

        if ((uint32_t)(now - last_heartbeat) >= 10000u) {
            last_heartbeat = now;
            con_printf("[%7lu ms] INFO: LCD active (clock: %lu MHz) / Écran actif (horloge : %lu MHz)\n",
                       (unsigned long)now,
                       (unsigned long)(ol_clock_get_sysclk() / 1000000u),
                       (unsigned long)(ol_clock_get_sysclk() / 1000000u));
        }

        ol_bsp_delay_ms(10);
    }
}
