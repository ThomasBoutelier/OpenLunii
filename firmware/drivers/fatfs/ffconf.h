/* SPDX-License-Identifier: GPL-3.0-only */
/*---------------------------------------------------------------------------/
/  FatFs Configuration for OpenLunii (Lunii V2 / STM32F730)
/---------------------------------------------------------------------------/
/  Configured strictly for READ-ONLY access to SDSC, SDHC and SDXC media.
/  Complies with AGENTS.md safety rules: no write functions are compiled.
/---------------------------------------------------------------------------*/

#ifndef FFCONF_DEF
#define FFCONF_DEF 80386 /* Revision ID */

/*---------------------------------------------------------------------------/
/ Function Configurations
/---------------------------------------------------------------------------*/

/**
 * FF_FS_READONLY: 1 = Read-only mode.
 * Eliminates all write APIs (f_write, f_sync, f_unlink, f_mkdir, f_chmod,
 * f_rename, f_truncate, f_getfree). The firmware is physically and logically
 * incapable of modifying the filesystem.
 */
#define FF_FS_READONLY 1

/**
 * FF_FS_MINIMIZE: 0 = Full read navigation API.
 * Keeps f_stat, f_opendir, f_readdir, f_closedir, and f_lseek available.
 */
#define FF_FS_MINIMIZE 0

/**
 * FF_USE_FIND: 0 = Filtered directory search (f_findfirst/f_findnext) disabled.
 * Directory iteration via standard f_opendir / f_readdir is used instead.
 */
#define FF_USE_FIND 0

/**
 * FF_USE_MKFS: 0 = Format function (f_mkfs) disabled (strictly read-only).
 */
#define FF_USE_MKFS 0

/**
 * FF_USE_FASTSEEK: 0 = Fast seek table disabled to minimize RAM footprint.
 */
#define FF_USE_FASTSEEK 0

/**
 * FF_USE_EXPAND: 0 = File contiguous cluster expansion disabled.
 */
#define FF_USE_EXPAND 0

/**
 * FF_USE_CHMOD: 0 = Metadata modification disabled.
 */
#define FF_USE_CHMOD 0

/**
 * FF_USE_LABEL: 0 = Volume label read/write disabled.
 */
#define FF_USE_LABEL 0

/**
 * FF_USE_FORWARD: 0 = Direct stream forwarding disabled.
 */
#define FF_USE_FORWARD 0

/**
 * FF_USE_STRFUNC: 0 = String API functions (f_gets, f_putc, f_puts, f_printf) disabled.
 * Minimizes code size; binary streaming read via f_read is used.
 */
#define FF_USE_STRFUNC 0
#define FF_PRINT_LLI   0
#define FF_PRINT_FLOAT 0
#define FF_STRF_ENCODE 0

/*---------------------------------------------------------------------------/
/ Locale and Namespace Configurations
/---------------------------------------------------------------------------*/

/**
 * FF_CODE_PAGE: 850 = Latin 1 (Western European).
 * Matches French character sets used by Lunii audiobooks.
 * Only the compact 128-entry single-byte table uc850 is linked from ffunicode.c.
 */
#define FF_CODE_PAGE 850

/**
 * FF_USE_LFN: 1 = Enable Long File Names with static working buffer in BSS.
 * Avoids any dynamic memory allocation (AGENTS.md mandate: no malloc in firmware/app).
 */
#define FF_USE_LFN 1
#define FF_MAX_LFN 255

/**
 * FF_LFN_UNICODE: 2 = Character encoding on the API is UTF-8 (TCHAR = char).
 * Fully compatible with standard C strings, filesystem paths, and French accents.
 */
#define FF_LFN_UNICODE 2

/** Buffer sizes for directory enumeration */
#define FF_LFN_BUF 255
#define FF_SFN_BUF 12

/**
 * FF_FS_RPATH: 0 = Relative path disabled. Absolute paths ("/...") are used.
 */
#define FF_FS_RPATH 0

/**
 * FF_PATH_DEPTH: 10 = Maximum directory nesting depth on exFAT volumes.
 */
#define FF_PATH_DEPTH 10

/*---------------------------------------------------------------------------/
/ Drive/Volume Configurations
/---------------------------------------------------------------------------*/

/**
 * FF_VOLUMES: 1 = Single volume (SD card drive 0:).
 */
#define FF_VOLUMES 1

/** Volume string names disabled (drive index 0 is used) */
#define FF_STR_VOLUME_ID 0

/**
 * FF_MULTI_PARTITION: 0 = Single primary partition auto-detection.
 */
#define FF_MULTI_PARTITION 0

/**
 * Sector sizes: Fixed 512 bytes (standard for all SDSC, SDHC and SDXC cards).
 */
#define FF_MIN_SS 512
#define FF_MAX_SS 512

/**
 * FF_LBA64: 0 = 32-bit LBA (supports media up to 2 TB, sufficient for SD cards).
 */
#define FF_LBA64 0

/**
 * FF_USE_TRIM: 0 = TRIM/Erase commands disabled.
 */
#define FF_USE_TRIM 0

/*---------------------------------------------------------------------------/
/ System Configurations
/---------------------------------------------------------------------------*/

/**
 * FF_FS_TINY: 0 = Normal sector buffering in FIL object for best throughput.
 */
#define FF_FS_TINY 0

/**
 * FF_FS_EXFAT: 1 = Support exFAT filesystem (required for >= 64 GB SDXC cards).
 */
#define FF_FS_EXFAT 1

/**
 * FF_FS_NORTC: 1 = No real-time clock. Timestamps are not updated in read-only mode.
 */
#define FF_FS_NORTC  1
#define FF_NORTC_MON  1
#define FF_NORTC_MDAY 1
#define FF_NORTC_YEAR 2026

/**
 * FF_FS_CRTIME: 0 = File creation time in FILINFO disabled.
 */
#define FF_FS_CRTIME 0

/**
 * FF_FS_NOFSINFO: 0 = Standard FAT32 FSINFO handling.
 */
#define FF_FS_NOFSINFO 0

/**
 * FF_FS_LOCK: 0 = File lock disabled (must be 0 when FF_FS_READONLY is 1).
 */
#define FF_FS_LOCK 0

/**
 * FF_FS_REENTRANT: 0 = Single-task execution, no OS mutexes required.
 */
#define FF_FS_REENTRANT 0
#define FF_FS_TIMEOUT   1000

#endif /* FFCONF_DEF */
