/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file main_sd.c
 * @brief Diagnostic firmware: SD card (SDMMC2) and FatFs read-only verification.
 *
 * Runs strictly in RAM (no flash writes).
 * Operates on PLL 96 MHz with 48 MHz SDMMC kernel clock.
 *
 * Verifications:
 *   1. Card initialization via SDMMC2 (CMD0, CMD8, ACMD41, CMD2, CMD3, CMD9, CMD7, ACMD6).
 *   2. Decodes card type, capacity, CSD registers, CID manufacturer and product name.
 *   3. Mounts FatFs filesystem in strictly read-only mode (FAT16/FAT32/exFAT).
 *   4. Enumerates root directory contents with file names and sizes.
 *   5. Fully reads a file to compute CRC-32 and measure read throughput.
 *   6. Prints PASS/FAIL verdicts on UART4 console (115200 baud).
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "bsp.h"
#include "core/ol_crc32.h"
#include "ff.h"
#include "ol_clock.h"
#include "ol_sdmmc.h"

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
    ol_uart_init(CONSOLE, ol_clock_get_pclk1(), OL_BOARD_CONSOLE_BAUD);
}

static const char *fs_type_name(BYTE type)
{
    switch (type) {
    case FS_FAT12: return "FAT12";
    case FS_FAT16: return "FAT16";
    case FS_FAT32: return "FAT32";
    case FS_EXFAT: return "exFAT";
    default:       return "Unknown";
    }
}

static void run_sd_diagnostic(void)
{
    con_printf("\n--- Starting SD Card & Filesystem Diagnostic / Diagnostic Carte SD ---\n");

    /* 1. Initialize SD card */
    ol_status_t st = ol_sdmmc_init();
    if (st != OL_OK) {
        con_printf("FAIL: SD card initialization failed (err %d) / ÉCHEC : Échec initialisation carte SD (%d)\n",
                   (int)st, (int)st);
        return;
    }

    const ol_sd_card_info_t *info = ol_sdmmc_get_card_info();
    con_printf("PASS: SD card initialized successfully / SUCCÈS : Carte SD initialisée avec succès\n");
    con_printf("INFO: Card Type / Type de carte : %s\n", ol_sd_card_type_name(info->card_type));
    con_printf("INFO: RCA / Adresse relative : 0x%04X\n", (unsigned)info->rca);
    con_printf("INFO: Capacity / Capacité : %lu MB (%lu sectors, %llu bytes)\n",
               (unsigned long)(info->capacity_bytes / (1024ULL * 1024ULL)),
               (unsigned long)info->sector_count,
               (unsigned long long)info->capacity_bytes);

    con_printf("INFO: Manufacturer / Fabricant : %s (MID: 0x%02X)\n",
               ol_sd_mid_name(info->cid.mid), (unsigned)info->cid.mid);
    con_printf("INFO: OEM ID : %s | Product Name / Nom produit : %s\n",
               info->cid.oid, info->cid.pnm);
    con_printf("INFO: Revision : %u.%u | Serial : 0x%08lX\n",
               (unsigned)info->cid.prv_major, (unsigned)info->cid.prv_minor,
               (unsigned long)info->cid.psn);
    con_printf("INFO: Manufacturing Date / Date de fabrication : %02u/%u\n",
               (unsigned)info->cid.mdt_month, (unsigned)info->cid.mdt_year);
    con_printf("INFO: CSD Version : %u | Read Block Length : %u bytes\n",
               (unsigned)(info->csd.csd_structure + 1u),
               (unsigned)info->csd.read_bl_len);

    /* 2. Mount Filesystem */
    static FATFS fs;
    FRESULT fr = f_mount(&fs, "", 1);
    if (fr != FR_OK) {
        con_printf("FAIL: FatFs mount failed (FR code %d) / ÉCHEC : Montage FatFs échoué (code %d)\n",
                   (int)fr, (int)fr);
        return;
    }
    con_printf("PASS: Filesystem mounted successfully (format: %s) / SUCCÈS : Système de fichiers monté (%s)\n",
               fs_type_name(fs.fs_type), fs_type_name(fs.fs_type));

    /* 3. List Root Directory */
    DIR dir;
    FILINFO fno;
    char candidate_file[FF_LFN_BUF + 2] = ""; /* "/" + long name + NUL */
    uint32_t candidate_size = 0;
    uint32_t file_count = 0;
    uint32_t dir_count = 0;
    uint64_t total_bytes = 0;

    fr = f_opendir(&dir, "/");
    if (fr != FR_OK) {
        con_printf("FAIL: Could not open root directory (FR code %d) / ÉCHEC : Impossible d'ouvrir la racine\n",
                   (int)fr);
        f_mount(NULL, "", 0);
        return;
    }

    con_printf("\nDirectory listing of / / Contenu du répertoire racine / :\n");
    con_printf("-----------------------------------------------------------------\n");

    while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0] != '\0') {
        ol_bsp_watchdog_kick();
        if (fno.fattrib & AM_DIR) {
            dir_count++;
            con_printf("  [DIR]   %-32s\n", fno.fname);
        } else {
            file_count++;
            total_bytes += fno.fsize;
            con_printf("  [FILE]  %-32s  %8lu bytes\n", fno.fname, (unsigned long)fno.fsize);

            /* Select candidate file for throughput test: prefer .bin or .mp3, or first file */
            if (candidate_file[0] == '\0' && fno.fsize > 0) {
                snprintf(candidate_file, sizeof(candidate_file), "/%s", fno.fname);
                candidate_size = (uint32_t)fno.fsize;
            } else if (fno.fsize > 0 && (strstr(fno.fname, ".mp3") || strstr(fno.fname, ".MP3") ||
                                         strstr(fno.fname, ".bin") || strstr(fno.fname, ".BIN"))) {
                snprintf(candidate_file, sizeof(candidate_file), "/%s", fno.fname);
                candidate_size = (uint32_t)fno.fsize;
            }
        }
    }
    f_closedir(&dir);
    con_printf("-----------------------------------------------------------------\n");
    con_printf("PASS: Root directory listed (%lu files, %lu dirs, %lu bytes total) / SUCCÈS : %lu fichier(s)\n",
               (unsigned long)file_count, (unsigned long)dir_count, (unsigned long)total_bytes,
               (unsigned long)file_count);

    /* 4. Benchmark file read and CRC-32 */
    if (candidate_file[0] != '\0') {
        FIL fil;
        fr = f_open(&fil, candidate_file, FA_READ);
        if (fr != FR_OK) {
            con_printf("FAIL: Could not open test file '%s' (FR code %d) / ÉCHEC : Ouverture impossible\n",
                       candidate_file, (int)fr);
        } else {
            con_printf("\nReading file '%s' (%lu bytes) / Lecture du fichier '%s'...\n",
                       candidate_file, (unsigned long)candidate_size, candidate_file);

            static uint8_t chunk[2048];
            uint32_t crc = 0;
            uint32_t read_bytes = 0;
            uint32_t t_start = ol_bsp_millis();

            while (read_bytes < candidate_size) {
                ol_bsp_watchdog_kick();
                UINT n = 0;
                fr = f_read(&fil, chunk, sizeof(chunk), &n);
                if (fr != FR_OK || n == 0) {
                    break;
                }
                crc = ol_crc32_update(crc, chunk, n);
                read_bytes += n;
            }

            uint32_t t_elapsed = ol_bsp_millis() - t_start;
            if (t_elapsed == 0) {
                t_elapsed = 1;
            }
            uint32_t throughput_kb_s = (uint32_t)(((uint64_t)read_bytes * 1000ULL) /
                                                 ((uint64_t)t_elapsed * 1024ULL));

            f_close(&fil);

            if (read_bytes == candidate_size) {
                con_printf("PASS: File '%s' read successfully (CRC-32: 0x%08lX, %lu bytes in %lu ms, %lu KB/s) / SUCCÈS : Fichier '%s' lu avec succès\n",
                           candidate_file, (unsigned long)crc, (unsigned long)read_bytes,
                           (unsigned long)t_elapsed, (unsigned long)throughput_kb_s, candidate_file);
            } else {
                con_printf("FAIL: Incomplete read (%lu of %lu bytes) / ÉCHEC : Lecture incomplète\n",
                           (unsigned long)read_bytes, (unsigned long)candidate_size);
            }
        }
    } else {
        con_printf("INFO: No files found in root directory for read throughput test / Aucun fichier à lire\n");
    }

    f_mount(NULL, "", 0);
    con_printf("\nWAIT-USER: Press 'r' on console to re-run diagnostic / Appuyez sur 'r' pour relancer.\n");
}

int main(void)
{
    /* 1. Raise SYSCLK to 96 MHz via PLL driven by HSI 16 MHz */
    ol_clock_pll_96mhz_from_hsi();
    ol_bsp_systick_init();

    /* 2. Initialize console UART4 on APB1 (48 MHz) */
    console_init();

    con_printf("\n\n=======================================================\n");
    con_printf("=== OpenLunii — DIAGNOSTIC CARTE SD / SD DIAGNOSTIC ===\n");
    con_printf("=======================================================\n");
    con_printf("Compiled / Compilé le " __DATE__ " " __TIME__ "\n");
    con_printf("SYSCLK: %lu MHz | PCLK1: %lu MHz | PCLK2: %lu MHz\n",
               (unsigned long)(ol_clock_get_sysclk() / 1000000u),
               (unsigned long)(ol_clock_get_pclk1() / 1000000u),
               (unsigned long)(ol_clock_get_pclk2() / 1000000u));
    con_printf("SDMMC2 Kernel Clock: 48 MHz (PLL48CLK) | Bus: 4-bit, 24 MHz\n");

    run_sd_diagnostic();

    for (;;) {
        ol_bsp_watchdog_kick();
        int c = ol_uart_getc(CONSOLE);
        if (c == 'r' || c == 'R') {
            run_sd_diagnostic();
        }
        ol_bsp_delay_ms(10);
    }
}
