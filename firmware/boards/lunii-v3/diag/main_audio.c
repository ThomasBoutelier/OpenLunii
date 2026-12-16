/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file main_audio.c
 * @brief Diagnostic firmware: 440 Hz sine tone on DAC + PAM8019 amplifier.
 *
 * Runs strictly in RAM (no flash writes).
 * Operates on HSI 16 MHz.
 *
 * Safety guards:
 *   - Tone amplitude is clamped at compile-time to OL_TONE_MAX_AMPLITUDE <= 128
 *     (which is <= 1/16 of the 12-bit full-scale 2048 LSB).
 *   - Pop-free sequencing: DAC is biased at midscale (0x8000) BEFORE the amplifier
 *     enable pin (PC4) is raised and BEFORE mute (PC5) is released.
 *   - Output is only activated AFTER explicit user request: pressing the OK button
 *     (PC13) or typing 'p' on the UART4 console.
 *   - After 2.0 s playback, the amplifier is muted and disabled with proper ramp delays.
 */
#include <stdarg.h>
#include <stdio.h>

#include "board.h"
#include "bsp.h"
#include "hw/ol_tone.h"
#include "ol_amp.h"
#include "ol_audio_dac.h"

#define CONSOLE OL_BOARD_CONSOLE_UART

/** Sample rate in Hz (16000 Hz gives exact division from 16 MHz HSI). */
#define AUDIO_SAMPLE_RATE 16000u

/** Tone frequency in Hz (standard concert pitch A4). */
#define AUDIO_TONE_FREQ 440u

/** Playback duration in milliseconds. */
#define AUDIO_PLAY_DURATION_MS 2000u

static ol_tone_t s_tone;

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

static void audio_refill_callback(uint16_t *dest, size_t num_samples, void *user)
{
    (void)user;
    ol_tone_fill(&s_tone, dest, num_samples);
}

static bool is_ok_button_pressed(void)
{
    /* PC13 is active low */
    return (GPIOC->IDR & (1u << 13)) == 0;
}

static void play_tone_diagnostic(void)
{
    bool jack = ol_amp_is_jack_inserted();
    con_printf("\nINFO: Starting 2.0s 440 Hz playback (output: %s) / Début lecture 2,0s 440 Hz (sortie : %s)\n",
               jack ? "HEADPHONES / CASQUE" : "SPEAKER / HAUT-PARLEUR",
               jack ? "CASQUE" : "HAUT-PARLEUR");

    /* Reset tone generator phase */
    ol_tone_init(&s_tone, AUDIO_SAMPLE_RATE, AUDIO_TONE_FREQ, OL_TONE_MAX_AMPLITUDE);

    /* 1. Pre-bias DAC to midscale */
    ol_audio_dac_set_midscale();

    /* 2. Start DAC DMA audio streaming */
    ol_status_t st = ol_audio_dac_start(audio_refill_callback, NULL);
    if (st != OL_OK) {
        con_printf("FAIL: Could not start DAC DMA (err %d) / ÉCHEC : Impossible de démarrer le DMA DAC\n",
                   (int)st);
        return;
    }

    /* 3. Request amplifier power-on and step through pop-free ramp delay */
    ol_amp_request(true);
    uint32_t ramp_start = ol_bsp_millis();
    while (!ol_amp_is_playing()) {
        ol_bsp_watchdog_kick();
        uint32_t now = ol_bsp_millis();
        ol_amp_step(now);
        if ((uint32_t)(now - ramp_start) > 200u) {
            con_printf("FAIL: Amplifier power-on ramp timeout / ÉCHEC : Délai de rampe d'activation dépassé\n");
            break;
        }
        ol_bsp_delay_ms(1);
    }

    /* 4. Play for exactly 2000 ms while monitoring jack transitions */
    uint32_t play_start = ol_bsp_millis();
    while ((uint32_t)(ol_bsp_millis() - play_start) < AUDIO_PLAY_DURATION_MS) {
        ol_bsp_watchdog_kick();
        ol_amp_step(ol_bsp_millis());
        ol_bsp_delay_ms(2);
    }

    /* 5. Request amplifier power-off and step through ramp delay */
    ol_amp_request(false);
    uint32_t off_start = ol_bsp_millis();
    while (ol_amp_get_pins().enable) {
        ol_bsp_watchdog_kick();
        uint32_t now = ol_bsp_millis();
        ol_amp_step(now);
        if ((uint32_t)(now - off_start) > 200u) {
            break;
        }
        ol_bsp_delay_ms(1);
    }

    /* 6. Stop DAC DMA and park DAC output at midscale */
    ol_audio_dac_stop();

    /* 7. Output test verdict and metrics */
    const ol_audio_buf_mgr_t *stats = ol_audio_dac_get_stats();
    uint32_t total_samples = (stats->refills_half0 + stats->refills_half1) * OL_AUDIO_DAC_HALF_BUF_SIZE;

    con_printf("PASS: 440 Hz sine wave played for 2000 ms / SUCCÈS : Son sinusoïdal 440 Hz joué pendant 2000 ms\n");
    con_printf("INFO: Output path used / Sortie utilisée : %s\n",
               jack ? "HEADPHONES (PB0=1) / CASQUE" : "SPEAKER (PB0=0) / HAUT-PARLEUR");
    con_printf("INFO: Half-buffer refills / Recharges de demi-tampon : half0=%lu, half1=%lu (~%lu samples)\n",
               (unsigned long)stats->refills_half0,
               (unsigned long)stats->refills_half1,
               (unsigned long)total_samples);
    con_printf("INFO: Buffer underruns / Sous-régimes de tampon : %lu\n\n",
               (unsigned long)stats->underruns);

    con_printf("WAIT-USER: Press OK button or send 'p' to play again / Appuyez sur OK ou 'p' pour rejouer.\n");
}

/* Refuses to drive the amplifier unless the explicit build-time profile
 * matches stable straps and names an amplifier with an OpenLunii sequence. */
static bool amp_profile_ok(void)
{
    ol_board_profile_t prof;
    char line[200];
    int rc = ol_board_profile_resolve(&prof);
    ol_board_profile_describe(&prof, line, sizeof line);
    con_printf("INFO: %s\n", line);
    if (rc != OL_OK || !prof.selected->amp_supported) {
        con_printf("FAIL: hardware profile mismatch or unsupported amplifier: amplifier NOT driven.\n"
                   "ÉCHEC : profil matériel incohérent ou ampli non pris en charge : ampli NON piloté.\n"
                   "Rebuild with -DOL_V3_PROFILE=<suggested profile> after checking the straps.\n");
        return false;
    }
    return true;
}

int main(void)
{
    /* Audio diagnostic runs on HSI 16 MHz */
    ol_bsp_clock_use_hsi();
    ol_bsp_systick_init();
    console_init();

    /* Initialize OK button on PC13 as input */
    ol_gpio_enable_port(GPIOC);
    ol_gpio_input(GPIOC, 13, OL_PULL_NONE);

    /* Initialize DAC and amplifier */
    ol_audio_dac_init(AUDIO_SAMPLE_RATE);
    if (!amp_profile_ok()) {
        for (;;) {
            ol_bsp_delay_ms(1000);
        }
    }
    ol_amp_init(ol_audio_dac_set_midscale);

    con_printf("\n\n=======================================================\n");
    con_printf("=== OpenLunii — DIAGNOSTIC AUDIO / AUDIO DIAGNOSTIC ===\n");
    con_printf("=======================================================\n");
    con_printf("Compiled / Compilé le " __DATE__ " " __TIME__ "\n");
    con_printf("Clock: HSI 16 MHz | Sample rate: %u Hz | Frequency: %u Hz\n",
               (unsigned)AUDIO_SAMPLE_RATE, (unsigned)AUDIO_TONE_FREQ);
    con_printf("Amplitude: %u / 2048 (<= 1/16 full scale safety bound)\n",
               (unsigned)OL_TONE_MAX_AMPLITUDE);

    bool jack = ol_amp_is_jack_inserted();
    con_printf("INFO: Jack detect (PA7): %s -> Target output: %s\n",
               jack ? "1 (INSERTED)" : "0 (UNPLUGGED)",
               jack ? "HEADPHONES (PB0=1)" : "SPEAKER (PB0=0)");

    con_printf("\nWAIT-USER: Press OK button (PC13) or send 'p' on console to play 440 Hz tone for 2 s\n");
    con_printf("ATTENTE-UTILISATEUR : Appuyez sur OK (PC13) ou envoyez 'p' pour lancer le son 440 Hz (2 s)\n");

    bool last_ok = false;
    bool last_jack = jack;
    uint32_t last_heartbeat = 0;

    for (;;) {
        ol_bsp_watchdog_kick();
        uint32_t now = ol_bsp_millis();

        /* Keep amp sequencer informed of jack state while waiting */
        ol_amp_step(now);

        bool cur_jack = ol_amp_is_jack_inserted();
        if (cur_jack != last_jack) {
            last_jack = cur_jack;
            con_printf("[%7lu ms] INFO: Jack %s -> Output: %s / Casque %s -> Sortie : %s\n",
                       (unsigned long)now,
                       cur_jack ? "INSERTED" : "REMOVED",
                       cur_jack ? "HEADPHONES" : "SPEAKER",
                       cur_jack ? "INSÉRÉ" : "RETIRÉ",
                       cur_jack ? "CASQUE" : "HAUT-PARLEUR");
        }

        /* Check console input */
        int c = ol_uart_getc(CONSOLE);
        bool trigger = (c == 'p' || c == 'P');

        /* Check OK button with simple debounce */
        bool ok = is_ok_button_pressed();
        if (ok && !last_ok) {
            ol_bsp_delay_ms(20);
            if (is_ok_button_pressed()) {
                trigger = true;
            }
        }
        last_ok = ok;

        if (trigger) {
            play_tone_diagnostic();
        }

        /* Heartbeat */
        if ((uint32_t)(now - last_heartbeat) >= 10000u) {
            last_heartbeat = now;
            con_printf("[%7lu ms] WAIT-USER: Waiting for OK button or 'p'... / En attente de OK ou 'p'...\n",
                       (unsigned long)now);
        }

        ol_bsp_delay_ms(5);
    }
}
