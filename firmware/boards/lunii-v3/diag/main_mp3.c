/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file main_mp3.c
 * @brief Diagnostic firmware: MP3 playback from SD card through DAC and PAM8019 amplifier.
 *
 * Runs strictly in RAM (no flash writes).
 * Operates on PLL 96 MHz with 48 MHz SDMMC kernel clock.
 *
 * Pipeline:
 *   1. Mounts SD card read-only via FatFs and scans /diag or / for the first *.mp3.
 *   2. Opens MP3 with portable streaming minimp3 decoder (ol_mp3).
 *   3. Initializes DAC1 ch1 (PA4) and TIM6 TRGO DMA at track's exact sample rate.
 *   4. Low-volume attenuation (peak <= 1/16 full scale) and mono mixdown.
 *   5. Pop-free PAM8019 amplifier sequencing (ol_amp).
 *   6. Starts only after user confirmation (OK button on PC13 or 'p' on UART).
 *   7. Plays for up to 10 seconds (or until user stops with OK button / 's' on console).
 *   8. Reports frame decode times (min, max, avg), buffer underruns, and sample rate.
 *   9. Never writes.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "audio/ol_mp3.h"
#include "board.h"
#include "bsp.h"
#include "ff.h"
#include "ol_amp.h"
#include "ol_audio_dac.h"
#include "ol_clock.h"
#include "ol_sdmmc.h"

#define CONSOLE OL_BOARD_CONSOLE_UART

/** Playback duration limit in milliseconds. */
#define MP3_MAX_PLAY_DURATION_MS 10000u

/** Attenuation factor: 16 ensures peak amplitude is <= 1/16 of full scale (<= 128 / 2048). */
#define OL_MP3_VOLUME_ATTENUATION 16

/** Intermediate ring buffer size in uint16_t samples (must be power of two). */
#define DAC_RING_BUF_SIZE 4096u
#define DAC_RING_BUF_MASK (DAC_RING_BUF_SIZE - 1u)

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
    ol_uart_init(CONSOLE, ol_clock_get_pclk1(), OL_BOARD_CONSOLE_BAUD);
}

static bool is_ok_button_pressed(void)
{
    /* PC13 is active-low */
    return (GPIOC->IDR & (1u << 13)) == 0;
}

/* --- FatFs Stream Adapter for ol_mp3 --- */

static FIL s_mp3_file;

static int32_t mp3_fatfs_read(void *ctx, uint8_t *buf, size_t len)
{
    FIL *fp = (FIL *)ctx;
    UINT bytes_read = 0;
    FRESULT fr = f_read(fp, buf, (UINT)len, &bytes_read);
    if (fr != FR_OK) {
        return -1;
    }
    return (int32_t)bytes_read;
}

static int mp3_fatfs_seek(void *ctx, uint32_t offset)
{
    FIL *fp = (FIL *)ctx;
    FRESULT fr = f_lseek(fp, (FSIZE_t)offset);
    return (fr == FR_OK) ? 0 : -1;
}

/* --- Audio Ring Buffer --- */

static uint16_t s_ring_buf[DAC_RING_BUF_SIZE];
static volatile uint32_t s_ring_head;
static volatile uint32_t s_ring_tail;
static volatile uint32_t s_ring_count;
static volatile uint32_t s_ring_underruns;

static void ring_reset(void)
{
    s_ring_head = 0;
    s_ring_tail = 0;
    s_ring_count = 0;
    s_ring_underruns = 0;
    for (size_t i = 0; i < DAC_RING_BUF_SIZE; i++) {
        s_ring_buf[i] = OL_AUDIO_DAC_MIDSCALE;
    }
}

static void audio_refill_cb(uint16_t *dest, size_t num_samples, void *user)
{
    (void)user;
    size_t count = s_ring_count;
    if (count >= num_samples) {
        for (size_t i = 0; i < num_samples; i++) {
            dest[i] = s_ring_buf[s_ring_tail];
            s_ring_tail = (s_ring_tail + 1u) & DAC_RING_BUF_MASK;
        }
        s_ring_count -= num_samples;
    } else {
        /* Underrun: pop available samples, then fill with midscale silence */
        for (size_t i = 0; i < count; i++) {
            dest[i] = s_ring_buf[s_ring_tail];
            s_ring_tail = (s_ring_tail + 1u) & DAC_RING_BUF_MASK;
        }
        for (size_t i = count; i < num_samples; i++) {
            dest[i] = OL_AUDIO_DAC_MIDSCALE;
        }
        s_ring_count = 0;
        s_ring_underruns++;
    }
}

/* --- MP3 File Discovery --- */

static bool is_mp3_ext(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (dot == NULL) {
        return false;
    }
    return (strcmp(dot, ".mp3") == 0 || strcmp(dot, ".MP3") == 0 ||
            strcmp(dot, ".Mp3") == 0);
}

static bool find_first_mp3_in_dir(const char *dir_path, char *out_path, size_t max_len)
{
    DIR dir;
    FILINFO fno;
    FRESULT fr = f_opendir(&dir, dir_path);
    if (fr != FR_OK) {
        return false;
    }

    bool found = false;
    while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0] != '\0') {
        ol_bsp_watchdog_kick();
        if (!(fno.fattrib & AM_DIR)) {
            if (is_mp3_ext(fno.fname)) {
                if (strcmp(dir_path, "/") == 0) {
                    snprintf(out_path, max_len, "/%s", fno.fname);
                } else {
                    snprintf(out_path, max_len, "%s/%s", dir_path, fno.fname);
                }
                found = true;
                break;
            }
        }
    }
    f_closedir(&dir);
    return found;
}

static bool discover_mp3(char *out_path, size_t max_len)
{
    /* 1. Check /diag directory */
    if (find_first_mp3_in_dir("/diag", out_path, max_len)) {
        return true;
    }
    /* 2. Check / root directory */
    if (find_first_mp3_in_dir("/", out_path, max_len)) {
        return true;
    }
    return false;
}

/* --- Playback Engine --- */

static ol_mp3_t s_mp3;
static int16_t s_pcm_raw[OL_MP3_MAX_SAMPLES_PER_FRAME];

static void play_mp3_file(const char *path)
{
    con_printf("\nINFO: Opening MP3 file '%s' / Ouverture du fichier '%s'...\n", path, path);

    FRESULT fr = f_open(&s_mp3_file, path, FA_READ);
    if (fr != FR_OK) {
        con_printf("FAIL: Could not open file '%s' (FR code %d) / ÉCHEC : Fichier introuvable\n",
                   path, (int)fr);
        return;
    }

    ol_mp3_stream_t stream = {
        .ctx = &s_mp3_file,
        .read = mp3_fatfs_read,
        .seek = mp3_fatfs_seek,
    };

    int mp3_st = ol_mp3_open(&s_mp3, stream);
    if (mp3_st != OL_OK) {
        con_printf("FAIL: Could not parse MP3 stream (err %d) / ÉCHEC : Format MP3 non reconnu\n",
                   mp3_st);
        f_close(&s_mp3_file);
        return;
    }

    con_printf("PASS: MP3 stream opened / SUCCÈS : Flux MP3 ouvert\n");
    con_printf("INFO: Sample Rate / Fréquence d'échantillonnage : %lu Hz\n",
               (unsigned long)s_mp3.sample_rate);
    con_printf("INFO: Channels / Voies : %u (%s) | Bitrate : %lu kbps\n",
               (unsigned)s_mp3.channels,
               (s_mp3.channels == 2) ? "Stereo -> Mono mixdown" : "Mono",
               (unsigned long)s_mp3.bitrate_kbps);
    con_printf("INFO: Volume attenuation: 1/%u (Peak amplitude <= 1/16 full scale)\n",
               (unsigned)OL_MP3_VOLUME_ATTENUATION);

    bool jack = ol_amp_is_jack_inserted();
    con_printf("INFO: Output path / Sortie : %s\n",
               jack ? "HEADPHONES (PB0=1) / CASQUE" : "SPEAKER (PB0=0) / HAUT-PARLEUR");

    /* 1. Configure DAC sample rate to track's native frequency */
    ol_audio_dac_init(s_mp3.sample_rate);
    ring_reset();

    /* 2. Pre-decode initial frames into ring buffer to prime audio queue */
    uint32_t frames_decoded = 0;
    uint32_t min_decode_us = 0xFFFFFFFFu;
    uint32_t max_decode_us = 0;
    uint64_t total_decode_us = 0;
    bool eof_reached = false;

    while (s_ring_count + OL_MP3_MAX_SAMPLES_PER_FRAME <= DAC_RING_BUF_SIZE && !eof_reached) {
        int samples = 0;
        uint32_t c_start = DWT->CYCCNT;
        int dec_res = ol_mp3_decode(&s_mp3, s_pcm_raw, &samples);
        uint32_t c_elapsed = DWT->CYCCNT - c_start;

        uint32_t us = c_elapsed / (OL_CLOCK_PLL_SYSCLK_HZ / 1000000u);
        if (us < min_decode_us) min_decode_us = us;
        if (us > max_decode_us) max_decode_us = us;
        total_decode_us += us;
        frames_decoded++;

        if (dec_res != OL_OK || samples == 0) {
            eof_reached = true;
            break;
        }

        for (int i = 0; i < samples; i++) {
            int32_t mono_sample;
            if (s_mp3.channels == 2) {
                mono_sample = ((int32_t)s_pcm_raw[2 * i] + (int32_t)s_pcm_raw[2 * i + 1]) / 2;
            } else {
                mono_sample = (int32_t)s_pcm_raw[i];
            }
            int32_t atten = mono_sample / OL_MP3_VOLUME_ATTENUATION;
            uint16_t dac_val = (uint16_t)(((int32_t)0x8000 + atten) & 0xFFF0u);

            s_ring_buf[s_ring_head] = dac_val;
            s_ring_head = (s_ring_head + 1u) & DAC_RING_BUF_MASK;
            s_ring_count++;
        }
    }

    /* 3. Bias DAC to midscale before enabling amplifier */
    ol_audio_dac_set_midscale();

    /* 4. Start DAC DMA audio streaming */
    ol_status_t start_st = ol_audio_dac_start(audio_refill_cb, NULL);
    if (start_st != OL_OK) {
        con_printf("FAIL: Could not start DAC audio DMA (err %d) / ÉCHEC : Démarrage DMA DAC impossible\n",
                   (int)start_st);
        f_close(&s_mp3_file);
        return;
    }

    /* 5. Request amplifier power-on with pop-free ramp delay */
    ol_amp_request(true);
    uint32_t ramp_start = ol_bsp_millis();
    while (!ol_amp_is_playing()) {
        ol_bsp_watchdog_kick();
        uint32_t now = ol_bsp_millis();
        ol_amp_step(now);
        if ((uint32_t)(now - ramp_start) > 200u) {
            con_printf("FAIL: Amplifier ramp-up timeout / ÉCHEC : Délai rampe ampli dépassé\n");
            break;
        }
        ol_bsp_delay_ms(1);
    }

    con_printf("INFO: Playing audio... Press OK button or 's' to stop / Lecture en cours... (Max 10 s)\n");

    /* 6. Playback loop: decode on demand while monitoring duration and user stop */
    uint32_t play_start = ol_bsp_millis();
    bool stopped_by_user = false;

    while ((uint32_t)(ol_bsp_millis() - play_start) < MP3_MAX_PLAY_DURATION_MS) {
        ol_bsp_watchdog_kick();
        ol_amp_step(ol_bsp_millis());

        /* Check for stop triggers */
        if (is_ok_button_pressed()) {
            stopped_by_user = true;
            break;
        }
        int c = ol_uart_getc(CONSOLE);
        if (c == 's' || c == 'S' || c == 'q' || c == 'Q') {
            stopped_by_user = true;
            break;
        }

        /* If ring buffer has room, decode next frame */
        if (!eof_reached && (s_ring_count + OL_MP3_MAX_SAMPLES_PER_FRAME <= DAC_RING_BUF_SIZE)) {
            int samples = 0;
            uint32_t c_start = DWT->CYCCNT;
            int dec_res = ol_mp3_decode(&s_mp3, s_pcm_raw, &samples);
            uint32_t c_elapsed = DWT->CYCCNT - c_start;

            uint32_t us = c_elapsed / (OL_CLOCK_PLL_SYSCLK_HZ / 1000000u);
            if (us < min_decode_us) min_decode_us = us;
            if (us > max_decode_us) max_decode_us = us;
            total_decode_us += us;
            frames_decoded++;

            if (dec_res != OL_OK || samples == 0) {
                eof_reached = true;
            } else {
                for (int i = 0; i < samples; i++) {
                    int32_t mono_sample;
                    if (s_mp3.channels == 2) {
                        mono_sample = ((int32_t)s_pcm_raw[2 * i] + (int32_t)s_pcm_raw[2 * i + 1]) / 2;
                    } else {
                        mono_sample = (int32_t)s_pcm_raw[i];
                    }
                    int32_t atten = mono_sample / OL_MP3_VOLUME_ATTENUATION;
                    uint16_t dac_val = (uint16_t)(((int32_t)0x8000 + atten) & 0xFFF0u);

                    __disable_irq();
                    s_ring_buf[s_ring_head] = dac_val;
                    s_ring_head = (s_ring_head + 1u) & DAC_RING_BUF_MASK;
                    s_ring_count++;
                    __enable_irq();
                }
            }
        }

        if (eof_reached && s_ring_count == 0) {
            con_printf("INFO: End of MP3 file reached / Fin du fichier atteinte\n");
            break;
        }

        ol_bsp_delay_ms(1);
    }

    uint32_t played_ms = ol_bsp_millis() - play_start;

    /* 7. Request amplifier power-off with ramp delay */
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

    /* 8. Stop DAC DMA streaming */
    ol_audio_dac_stop();
    f_close(&s_mp3_file);

    /* 9. Output verdict and diagnostic statistics */
    uint32_t avg_decode_us = (frames_decoded > 0) ? (uint32_t)(total_decode_us / frames_decoded) : 0;
    const ol_audio_buf_mgr_t *dac_stats = ol_audio_dac_get_stats();

    con_printf("PASS: MP3 playback completed (%lu ms played, %lu frames) / SUCCÈS : Lecture MP3 terminée\n",
               (unsigned long)played_ms, (unsigned long)frames_decoded);
    con_printf("INFO: Reason stopped / Motif d'arrêt : %s\n",
               stopped_by_user ? "USER STOP (button or console)" : "TIME LIMIT (10s) / EOF");
    con_printf("INFO: Frames decoded / Trames décodées : %lu | Sample rate : %lu Hz\n",
               (unsigned long)frames_decoded, (unsigned long)s_mp3.sample_rate);
    con_printf("INFO: Decode time per frame / Temps de décodage par trame : min=%lu µs, avg=%lu µs, max=%lu µs\n",
               (unsigned long)min_decode_us, (unsigned long)avg_decode_us, (unsigned long)max_decode_us);
    con_printf("INFO: Half-buffer refills / Recharges : half0=%lu, half1=%lu\n",
               (unsigned long)dac_stats->refills_half0, (unsigned long)dac_stats->refills_half1);
    con_printf("INFO: DAC underruns : %lu | Ring buffer underruns : %lu\n",
               (unsigned long)dac_stats->underruns, (unsigned long)s_ring_underruns);

    con_printf("\nWAIT-USER: Press OK button or send 'p' to play again / Appuyez sur OK ou 'p' pour rejouer.\n");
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
    /* 1. Raise SYSCLK to 96 MHz via PLL driven by HSI 16 MHz */
    ol_clock_pll_96mhz_from_hsi();
    ol_bsp_systick_init();

    /* 2. Enable DWT cycle counter for precise microsecond profiling */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    /* 3. Initialize console UART4 on APB1 (48 MHz) */
    console_init();

    /* 4. Initialize OK button on PC13 */
    ol_gpio_enable_port(GPIOC);
    ol_gpio_input(GPIOC, 13, OL_PULL_NONE);

    /* 5. Initialize amplifier driver with DAC midscale callback */
    if (!amp_profile_ok()) {
        for (;;) {
            ol_bsp_delay_ms(1000);
        }
    }
    ol_amp_init(ol_audio_dac_set_midscale);

    con_printf("\n\n=======================================================\n");
    con_printf("=== OpenLunii — DIAGNOSTIC LECTURE MP3 / MP3 DIAG  ===\n");
    con_printf("=======================================================\n");
    con_printf("Compiled / Compilé le " __DATE__ " " __TIME__ "\n");
    con_printf("SYSCLK: %lu MHz | PCLK1: %lu MHz | PCLK2: %lu MHz\n",
               (unsigned long)(ol_clock_get_sysclk() / 1000000u),
               (unsigned long)(ol_clock_get_pclk1() / 1000000u),
               (unsigned long)(ol_clock_get_pclk2() / 1000000u));
    con_printf("Safety: Volume attenuated to <= 1/%u full scale\n",
               (unsigned)OL_MP3_VOLUME_ATTENUATION);

    /* 6. Initialize SDMMC2 card and mount FatFs */
    con_printf("\nInitializing SD card and mounting FatFs read-only...\n");
    ol_status_t sd_st = ol_sdmmc_init();
    if (sd_st != OL_OK) {
        con_printf("FAIL: SD card init failed (err %d) / ÉCHEC : Carte SD non initialisée\n",
                   (int)sd_st);
        for (;;) {
            ol_bsp_watchdog_kick();
            ol_bsp_delay_ms(100);
        }
    }

    static FATFS fs;
    FRESULT fr = f_mount(&fs, "", 1);
    if (fr != FR_OK) {
        con_printf("FAIL: Filesystem mount failed (FR code %d) / ÉCHEC : Montage impossible\n",
                   (int)fr);
        for (;;) {
            ol_bsp_watchdog_kick();
            ol_bsp_delay_ms(100);
        }
    }

    /* 7. Discover first MP3 file */
    char mp3_path[2 * (FF_LFN_BUF + 2)] = ""; /* dir + "/" + long name */
    if (!discover_mp3(mp3_path, sizeof(mp3_path))) {
        con_printf("FAIL: No *.mp3 found in /diag or / / Aucun fichier .mp3 trouvé\n");
        con_printf("WAIT-USER: Type absolute path on console (e.g. /my_track.mp3): \n");
    } else {
        con_printf("PASS: Found MP3 file / Fichier trouvé : '%s'\n", mp3_path);
        con_printf("\nWAIT-USER: Press OK button (PC13) or send 'p' on console to start playback (10s)\n");
        con_printf("ATTENTE-UTILISATEUR : Appuyez sur OK (PC13) ou envoyez 'p' pour lancer la lecture (10s)\n");
    }

    bool last_ok = false;
    bool last_jack = ol_amp_is_jack_inserted();
    char input_buf[128];
    size_t input_idx = 0;

    for (;;) {
        ol_bsp_watchdog_kick();
        uint32_t now = ol_bsp_millis();
        ol_amp_step(now);

        /* Monitor headphone jack state */
        bool cur_jack = ol_amp_is_jack_inserted();
        if (cur_jack != last_jack) {
            last_jack = cur_jack;
            con_printf("[%7lu ms] INFO: Jack %s -> Target Output: %s / Casque %s\n",
                       (unsigned long)now,
                       cur_jack ? "INSERTED" : "REMOVED",
                       cur_jack ? "HEADPHONES" : "SPEAKER",
                       cur_jack ? "INSÉRÉ" : "RETIRÉ");
        }

        /* Check console input */
        int c = ol_uart_getc(CONSOLE);
        bool trigger = false;

        if (c > 0) {
            if (c == 'p' || c == 'P') {
                if (mp3_path[0] != '\0') {
                    trigger = true;
                }
            } else if (c == '\r' || c == '\n') {
                if (input_idx > 0) {
                    input_buf[input_idx] = '\0';
                    snprintf(mp3_path, sizeof(mp3_path), "%s", input_buf);
                    input_idx = 0;
                    con_printf("\nPath set to: '%s'\n", mp3_path);
                    trigger = true;
                }
            } else if (input_idx + 1 < sizeof(input_buf)) {
                input_buf[input_idx++] = (char)c;
                ol_uart_putc(CONSOLE, (char)c);
            }
        }

        /* Check OK button with debounce */
        bool ok = is_ok_button_pressed();
        if (ok && !last_ok) {
            ol_bsp_delay_ms(20);
            if (is_ok_button_pressed() && mp3_path[0] != '\0') {
                trigger = true;
            }
        }
        last_ok = ok;

        if (trigger) {
            play_mp3_file(mp3_path);
        }

        ol_bsp_delay_ms(5);
    }
}
