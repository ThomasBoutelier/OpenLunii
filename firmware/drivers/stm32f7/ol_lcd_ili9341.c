/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_lcd_ili9341.c
 * @brief STM32F730 ILI9341 LCD display driver implementation.
 */
#include "ol_lcd_ili9341.h"

#include "bsp.h"

static inline void spi_tx_byte(uint8_t b)
{
    while (!(SPI4->SR & SPI_SR_TXE)) {
    }
    *(volatile uint8_t *)&SPI4->DR = b;
}

static inline void spi_wait_idle(void)
{
    while (!(SPI4->SR & SPI_SR_TXE)) {
    }
    while (SPI4->SR & SPI_SR_BSY) {
    }
}

static void send_cmd_record(const ol_ili9341_cmd_t *cmd)
{
    ol_gpio_write(GPIOE, 15, false); /* CS low */
    ol_gpio_write(GPIOE, 11, false); /* D/C low for command */
    spi_tx_byte(cmd->cmd);
    spi_wait_idle();

    if (cmd->len > 0) {
        ol_gpio_write(GPIOE, 11, true); /* D/C high for data payload */
        for (uint8_t i = 0; i < cmd->len; i++) {
            spi_tx_byte(cmd->data[i]);
        }
        spi_wait_idle();
    }

    ol_gpio_write(GPIOE, 15, true); /* CS high */

    if (cmd->delay_ms > 0) {
        ol_bsp_delay_ms(cmd->delay_ms);
    }
}

void ol_lcd_ili9341_set_backlight(bool on)
{
    ol_gpio_write(GPIOE, 9, on);
}

void ol_lcd_ili9341_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    ol_ili9341_cmd_t cmds[OL_ILI9341_WINDOW_CMD_COUNT];
    size_t count = ol_ili9341_seq_window(cmds, OL_ARRAY_SIZE(cmds), x0, y0, x1, y1);
    for (size_t i = 0; i < count; i++) {
        send_cmd_record(&cmds[i]);
    }
}

void ol_lcd_ili9341_push_pixels(const uint16_t *pixels, size_t count)
{
    if (pixels == NULL || count == 0) {
        return;
    }

    ol_gpio_write(GPIOE, 15, false); /* CS low */
    ol_gpio_write(GPIOE, 11, true);  /* D/C high (pixel data) */

    for (size_t i = 0; i < count; i++) {
        uint16_t px = pixels[i];
        spi_tx_byte((uint8_t)(px >> 8));
        spi_tx_byte((uint8_t)(px & 0xFFu));
    }

    spi_wait_idle();
    ol_gpio_write(GPIOE, 15, true); /* CS high */
}

void ol_lcd_ili9341_flush_band(void *user, const ol_gfx_band_t *band)
{
    (void)user;
    if (band == NULL || band->px == NULL || band->w == 0 || band->h == 0) {
        return;
    }
    if (band->y0 < 0 || (uint16_t)band->y0 >= OL_LCD_HEIGHT) {
        return;
    }

    uint16_t y0 = (uint16_t)band->y0;
    uint16_t y1 = (uint16_t)(y0 + band->h - 1u);
    uint16_t x0 = 0;
    uint16_t x1 = (uint16_t)(band->w - 1u);

    ol_lcd_ili9341_set_window(x0, y0, x1, y1);
    ol_lcd_ili9341_push_pixels(band->px, (size_t)band->w * band->h);
}

ol_status_t ol_lcd_ili9341_init(void)
{
    /* 1. Enable GPIO port E and configure control pins */
    ol_gpio_enable_port(GPIOE);

    /* Backlight PE9: start off */
    ol_gpio_output(GPIOE, 9, false);

    /* D/C PE11: output, default low (command) */
    ol_gpio_output(GPIOE, 11, false);

    /* RESET PE13: output, default high (inactive) */
    ol_gpio_output(GPIOE, 13, true);

    /* CS PE15: output, default high (deselected) */
    ol_gpio_output(GPIOE, 15, true);

    /* 2. Configure SPI4 pins: PE12 (SCK, AF5), PE14 (MOSI, AF5) */
    ol_gpio_af(GPIOE, 12, 5);
    ol_gpio_af(GPIOE, 14, 5);

    /* 3. Configure SPI4 peripheral: 8-bit, mode 0 (CPOL=0, CPHA=0), Master, SSM/SSI */
    RCC->APB2ENR |= RCC_APB2ENR_SPI4EN;
    (void)RCC->APB2ENR;

    SPI4->CR1 = 0;
    SPI4->CR2 = (7u << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;
    SPI4->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (0u << SPI_CR1_BR_Pos) | SPI_CR1_SPE;

    /* 4. Hardware reset pulse on PE13 */
    ol_gpio_write(GPIOE, 13, false);
    ol_bsp_delay_ms(20);
    ol_gpio_write(GPIOE, 13, true);
    ol_bsp_delay_ms(120);

    /* 5. Execute standard ILI9341 initialization command sequence */
    ol_ili9341_cmd_t init_cmds[OL_ILI9341_INIT_CMD_COUNT];
    size_t cmd_count = ol_ili9341_seq_init(init_cmds, OL_ARRAY_SIZE(init_cmds));
    for (size_t i = 0; i < cmd_count; i++) {
        send_cmd_record(&init_cmds[i]);
    }

    /* 6. Turn on backlight */
    ol_lcd_ili9341_set_backlight(true);

    return OL_OK;
}

static void port_flush_band(void *ctx, const ol_gfx_band_t *band)
{
    (void)ctx;
    ol_lcd_ili9341_flush_band(NULL, band);
}

static void port_set_backlight(void *ctx, bool on)
{
    (void)ctx;
    ol_lcd_ili9341_set_backlight(on);
}

ol_display_port_t ol_lcd_ili9341_get_port(void)
{
    ol_display_port_t p = {
        .ctx = NULL,
        .flush_band = port_flush_band,
        .set_backlight = port_set_backlight,
    };
    return p;
}
