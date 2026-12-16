/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * OpenLunii — minimal validation program ("hello"), UART or debugger watch.
 *
 * Purpose: prove later that OUR code runs on a target, with the smallest
 * possible dependency set (BSP only: no app manager, no MP3, no FatFs, no
 * network, no hardware profile). It is a RAM image like every V3 image and
 * is meant only for a development platform prepared by a documented method
 * (opened `v3-a` with an SWD probe, docs/development/first-hardware-steps.md,
 * or an authorised STM32F72x board). It is never installed on a locked Lunii
 * (docs/installation/feasibility-study.md).
 *
 * Observable behaviour: UART4 (PA0 TX, 115200 8N1) prints a banner, then
 * "tick N" every second. The watch build only updates ol_hello_seconds
 * in SRAM for a debugger watch window. It configures no GPIO.
 *
 * UART build pins driven: PA0 (UART4_TX, AF8) only; PA1 is configured as UART4_RX
 * (input). The screen backlight (PE9) is deliberately NOT driven: its circuit
 * and safe drive (PWM frequency, maximum level, stored per device) are not
 * documented, and a low duty cycle alone does not bound the peak current.
 *
 * It reads no protected register (no UID, no flash size, no option bytes)
 * and never touches flash, QSPI or the watchdog. Clock: HSI 16 MHz (no PLL,
 * no flash wait-state change).
 */
#include "bsp.h"

volatile uint32_t ol_hello_seconds;

#ifndef OL_HELLO_WATCH
#define CONSOLE UART4

static void console_init(void)
{
    ol_gpio_enable_port(GPIOA);
    RCC->APB1ENR |= RCC_APB1ENR_UART4EN;
    (void)RCC->APB1ENR;
    ol_gpio_af(GPIOA, 0, 8); /* PA0 = UART4_TX (AF8) */
    ol_gpio_af(GPIOA, 1, 8); /* PA1 = UART4_RX (AF8) */
    ol_uart_init(CONSOLE, OL_BSP_SYSCLK_HZ, 115200u);
}

/* Ten decimal digits suffice for UINT32_MAX. The BSP expands LF to CRLF. */
static void print_tick(uint32_t seconds)
{
    char digits[12];
    char *p = digits + sizeof digits;
    *--p = '\0';
    *--p = '\n';
    do {
        *--p = (char)('0' + seconds % 10u);
        seconds /= 10u;
    } while (seconds);
    ol_uart_puts(CONSOLE, "tick ");
    ol_uart_puts(CONSOLE, p);
}
#endif

int main(void)
{
    ol_bsp_clock_use_hsi();
    ol_bsp_systick_init();
#ifndef OL_HELLO_WATCH
    console_init();
    ol_uart_puts(CONSOLE, "\n=== OpenLunii hello (RAM, UART only) ===\n"
                          "If you read this, OpenLunii code is running.\n");
#endif
    uint32_t last = ol_bsp_millis();
    for (;;) {
        uint32_t now = ol_bsp_millis();
        if ((uint32_t)(now - last) >= 1000u) {
            last += 1000u;
            ol_hello_seconds++;
#ifndef OL_HELLO_WATCH
            print_tick(ol_hello_seconds);
#endif
        }
    }
}
