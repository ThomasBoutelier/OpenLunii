/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * OpenLunii — minimal validation program ("hello").
 *
 * Purpose: prove later that OUR code runs on a target, with the smallest
 * possible dependency set (BSP only: no app manager, no MP3, no FatFs, no
 * network, no hardware profile). It is RAM-only like every V3 image and is
 * never installed on a locked Lunii (docs/installation/feasibility-study.md).
 *
 * Observable behaviour (any of them is enough to conclude "our code runs"):
 *   1. UART4 (PA0 TX, 115200 8N1): banner, then "tick N" every second;
 *   2. screen backlight on PE9 (TIM1_CH1 pin, used here as a plain GPIO
 *      output, DOC-D) blinks 0.5 s on / 0.5 s off, visible even without a
 *      UART adapter. During the "on" half it is driven at a 10 % duty cycle
 *      (1 ms high every 10 ms): the safe backlight drive is not validated
 *      (the device data even store a per-device maximum level), so the
 *      average drive stays far below a full-on output (HYP: harmless).
 *
 * It drives no other pin, reads no protected register (no UID, no flash
 * size, no option bytes) and never touches flash, QSPI or the watchdog.
 * Clock: HSI 16 MHz (no PLL, no flash wait-state change).
 */
#include <stdio.h>

#include "bsp.h"

#define CONSOLE UART4
#define BACKLIGHT_PORT GPIOE
#define BACKLIGHT_PIN 9u

static void console_init(void)
{
    ol_gpio_enable_port(GPIOA);
    RCC->APB1ENR |= RCC_APB1ENR_UART4EN;
    (void)RCC->APB1ENR;
    ol_gpio_af(GPIOA, 0, 8); /* PA0 = UART4_TX (AF8) */
    ol_gpio_af(GPIOA, 1, 8); /* PA1 = UART4_RX (AF8) */
    ol_uart_init(CONSOLE, OL_BSP_SYSCLK_HZ, 115200u);
}

int main(void)
{
    ol_bsp_clock_use_hsi();
    ol_bsp_systick_init();
    console_init();
    ol_gpio_enable_port(BACKLIGHT_PORT);
    ol_gpio_output(BACKLIGHT_PORT, BACKLIGHT_PIN, false);

    ol_uart_puts(CONSOLE, "\r\n=== OpenLunii hello (RAM) ===\r\n"
                          "If you read this, OpenLunii code is running.\r\n");
    uint32_t tick = 0;
    uint32_t last = ol_bsp_millis();
    bool on = true;
    for (;;) {
        uint32_t now = ol_bsp_millis();
        /* 10 % duty cycle at 100 Hz during the visible half-period. */
        ol_gpio_write(BACKLIGHT_PORT, BACKLIGHT_PIN, on && (now % 10u) == 0u);
        if ((uint32_t)(now - last) >= 500u) {
            last = now;
            on = !on;
            if (on) {
                char line[32];
                snprintf(line, sizeof line, "tick %lu\r\n", (unsigned long)++tick);
                ol_uart_puts(CONSOLE, line);
            }
        }
    }
}
