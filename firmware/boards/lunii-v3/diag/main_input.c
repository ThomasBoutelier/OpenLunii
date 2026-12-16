/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file main_input.c
 * @brief Diagnostic firmware: inputs (buttons, wheel, jack, USB, HW version).
 *
 * Runs strictly in RAM (no flash writes).
 * Monitors and logs state transitions on UART4 (PA0 TX / PA1 RX, 115200 8N1).
 *
 * Pins tested (DOC-D):
 *   PA2:  HOME button (active low)
 *   PC1:  PAUSE button (active low)
 *   PC13: OK button (active low)
 *   PD10..PD13: 10-position absolute rotary wheel
 *   PA7:  Jack (analog ADC2_IN7 on V3: the digital level is indicative only)
 *   PB13: USB presence detect (1 = connected, V3)
 *   PD0/PD1 revision, PD3 amplifier and PD4 charger straps (ol_v3_profile.h)
 */
#include <stdarg.h>
#include <stdio.h>

#include "board.h"
#include "bsp.h"
#include "input/ol_input.h"

#define CONSOLE OL_BOARD_CONSOLE_UART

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
    ol_uart_init(CONSOLE, OL_BSP_SYSCLK_HZ, OL_BOARD_CONSOLE_BAUD);
}

static void gpio_inputs_init(void)
{
    ol_gpio_enable_port(GPIOA);
    ol_gpio_enable_port(GPIOB);
    ol_gpio_enable_port(GPIOC);
    ol_gpio_enable_port(GPIOD);

    /* Buttons: active low without internal pull (external pull-ups) */
    ol_gpio_input(GPIOA, 2, OL_PULL_NONE);  /* HOME */
    ol_gpio_input(GPIOC, 1, OL_PULL_NONE);  /* PAUSE */
    ol_gpio_input(GPIOC, 13, OL_PULL_NONE); /* OK */

    /* Wheel: PD10..PD13 */
    ol_gpio_input(GPIOD, 10, OL_PULL_NONE);
    ol_gpio_input(GPIOD, 11, OL_PULL_NONE);
    ol_gpio_input(GPIOD, 12, OL_PULL_NONE);
    ol_gpio_input(GPIOD, 13, OL_PULL_NONE);

    /* Jack: PA7 is an analog input on V3; read passively, no pull. */
    ol_gpio_input(GPIOA, 7, OL_PULL_NONE);

    /* USB: PB13, active high on V3, no pull. */
    ol_gpio_input(GPIOB, 13, OL_PULL_NONE);
}

static void print_profile(void)
{
    ol_board_profile_t prof;
    char line[200];
    int rc = ol_board_profile_resolve(&prof);
    ol_board_profile_describe(&prof, line, sizeof line);
    con_printf("%s: %s\n", rc == OL_OK ? "PASS" : "INFO", line);
}

static bool read_jack(void)
{
    return (GPIOA->IDR & (1u << 7)) != 0;
}

static bool read_usb(void)
{
    return (GPIOB->IDR & (1u << 13)) != 0;
}

static uint8_t read_raw_buttons(void)
{
    uint8_t mask = 0;
    if ((GPIOA->IDR & (1u << 2)) == 0) mask |= (1u << OL_BTN_HOME);
    if ((GPIOC->IDR & (1u << 1)) == 0) mask |= (1u << OL_BTN_PAUSE);
    if ((GPIOC->IDR & (1u << 13)) == 0) mask |= (1u << OL_BTN_OK);
    return mask;
}

static void print_snapshot(void)
{
    con_printf("--- Snapshot / État instantané ---\n");
    print_profile();
    con_printf("  PA2 (HOME)   : %u\n", (unsigned)((GPIOA->IDR >> 2) & 1u));
    con_printf("  PC1 (PAUSE)  : %u\n", (unsigned)((GPIOC->IDR >> 1) & 1u));
    con_printf("  PC13 (OK)    : %u\n", (unsigned)((GPIOC->IDR >> 13) & 1u));
    con_printf("  PA7 (JACK)   : %u (%s)\n", (unsigned)((GPIOA->IDR >> 7) & 1u),
               read_jack() ? "INSERTED / INSÉRÉ" : "REMOVED / RETIRÉ");
    con_printf("  PB13 (USB)   : %u (%s)\n", (unsigned)((GPIOB->IDR >> 13) & 1u),
               read_usb() ? "CONNECTED / BRANCHÉ" : "UNPLUGGED / DÉBRANCHÉ");
    uint8_t code = ol_wheel_code_from_gpiod(GPIOD->IDR);
    con_printf("  Wheel / Molette (PD10..13) : code %u\n", (unsigned)code);
}

int main(void)
{
    ol_bsp_clock_use_hsi();
    ol_bsp_systick_init();
    console_init();
    gpio_inputs_init();

    con_printf("\n\n=======================================================\n");
    con_printf("=== OpenLunii — DIAGNOSTIC ENTRÉES / INPUT DIAGNOSTIC ===\n");
    con_printf("=======================================================\n");
    con_printf("Compiled / Compilé le " __DATE__ " " __TIME__ "\n");
    con_printf("Target: Lunii V3 (STM32F730) in RAM\n");

    print_profile();

    bool last_jack = read_jack();
    bool last_usb = read_usb();
    con_printf("INFO: Initial Jack: %s / Casque initial : %s\n",
               last_jack ? "INSERTED / INSÉRÉ" : "REMOVED / RETIRÉ",
               last_jack ? "INSÉRÉ" : "RETIRÉ");
    con_printf("INFO: Initial USB: %s / USB initial : %s\n",
               last_usb ? "CONNECTED / BRANCHÉ" : "DISCONNECTED / DÉBRANCHÉ",
               last_usb ? "BRANCHÉ" : "DÉBRANCHÉ");

    ol_buttons_t buttons;
    ol_buttons_init(&buttons, 20, 800);

    ol_wheel_t wheel;
    ol_wheel_init(&wheel, 3);

    con_printf("WAIT-USER: Press OK, PAUSE, HOME; turn wheel; plug/unplug jack and USB.\n");
    con_printf("ATTENTE-UTILISATEUR : Appuyez sur OK, PAUSE, MAISON ; tournez la molette ; testez casque et USB.\n");
    con_printf("Commands / Commandes : 's'=snapshot, 'h'=help\n\n");

    uint32_t last_heartbeat = 0;

    for (;;) {
        ol_bsp_watchdog_kick();
        uint32_t now = ol_bsp_millis();

        /* 1. Poll Buttons */
        uint8_t raw_btns = read_raw_buttons();
        ol_event_t evts[4];
        size_t nevts = ol_buttons_update(&buttons, now, raw_btns, evts, OL_ARRAY_SIZE(evts));
        for (size_t i = 0; i < nevts; i++) {
            switch (evts[i]) {
            case OL_EVT_OK:
                con_printf("[%7lu ms] PASS: OK button pressed / SUCCÈS : Bouton OK validé\n",
                           (unsigned long)now);
                break;
            case OL_EVT_OK_LONG:
                con_printf("[%7lu ms] PASS: OK button long press / SUCCÈS : Bouton OK appui long\n",
                           (unsigned long)now);
                break;
            case OL_EVT_PAUSE:
                con_printf("[%7lu ms] PASS: PAUSE button pressed / SUCCÈS : Bouton PAUSE validé\n",
                           (unsigned long)now);
                break;
            case OL_EVT_PAUSE_LONG:
                con_printf("[%7lu ms] PASS: PAUSE button long press / SUCCÈS : Bouton PAUSE appui long\n",
                           (unsigned long)now);
                break;
            case OL_EVT_HOME:
                con_printf("[%7lu ms] PASS: HOME button pressed / SUCCÈS : Bouton MAISON validé\n",
                           (unsigned long)now);
                break;
            case OL_EVT_HOME_LONG:
                con_printf("[%7lu ms] PASS: HOME button long press / SUCCÈS : Bouton MAISON appui long\n",
                           (unsigned long)now);
                break;
            default:
                break;
            }
        }

        /* 2. Poll Wheel */
        uint8_t wheel_code = ol_wheel_code_from_gpiod(GPIOD->IDR);
        int step = ol_wheel_update(&wheel, wheel_code);
        if (step != 0) {
            con_printf("[%7lu ms] PASS: Wheel %s -> position %u (code %u) / SUCCÈS : Molette %s -> pos %u\n",
                       (unsigned long)now,
                       step > 0 ? "CW (+1)" : "CCW (-1)",
                       (unsigned)wheel.pos, (unsigned)wheel_code,
                       step > 0 ? "horaire (+1)" : "anti-horaire (-1)",
                       (unsigned)wheel.pos);
        }

        /* 3. Poll Jack Detect */
        bool cur_jack = read_jack();
        if (cur_jack != last_jack) {
            last_jack = cur_jack;
            con_printf("[%7lu ms] PASS: Jack %s / SUCCÈS : Casque %s (PA7=%u)\n",
                       (unsigned long)now,
                       cur_jack ? "INSERTED" : "REMOVED",
                       cur_jack ? "INSÉRÉ" : "RETIRÉ",
                       cur_jack ? 1u : 0u);
        }

        /* 4. Poll USB Detect */
        bool cur_usb = read_usb();
        if (cur_usb != last_usb) {
            last_usb = cur_usb;
            con_printf("[%7lu ms] PASS: USB %s / SUCCÈS : USB %s (PB13=%u)\n",
                       (unsigned long)now,
                       cur_usb ? "CONNECTED" : "UNPLUGGED",
                       cur_usb ? "BRANCHÉ" : "DÉBRANCHÉ",
                       (unsigned)((GPIOB->IDR >> 13) & 1u));
        }

        /* 5. Console commands */
        int c = ol_uart_getc(CONSOLE);
        if (c == 's') {
            print_snapshot();
        } else if (c == 'h') {
            con_printf("Commands: 's' for snapshot, 'h' for help\n");
        }

        /* Heartbeat every 10 seconds */
        if ((uint32_t)(now - last_heartbeat) >= 10000u) {
            last_heartbeat = now;
            con_printf("[%7lu ms] INFO: Running / En cours... (heartbeat)\n", (unsigned long)now);
        }

        ol_bsp_delay_ms(2);
    }
}
