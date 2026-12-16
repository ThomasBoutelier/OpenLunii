/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file diskio.c
 * @brief FatFs low-level disk I/O interface for STM32F7 SDMMC2 (READ-ONLY).
 */
#include "ff.h"
#include "diskio.h"
#include "ol_sdmmc.h"

DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv != 0) {
        return STA_NOINIT;
    }
    if (ol_sdmmc_is_ready()) {
        return 0;
    }
    ol_status_t st = ol_sdmmc_init();
    if (st != OL_OK) {
        return STA_NOINIT;
    }
    return 0;
}

DSTATUS disk_status(BYTE pdrv)
{
    if (pdrv != 0) {
        return STA_NOINIT;
    }
    if (!ol_sdmmc_is_ready()) {
        return STA_NOINIT;
    }
    return 0;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    if (pdrv != 0 || buff == NULL || count == 0) {
        return RES_PARERR;
    }
    if (!ol_sdmmc_is_ready()) {
        return RES_NOTRDY;
    }
    ol_status_t st = ol_sdmmc_read_blocks((uint32_t)sector, count, buff);
    if (st != OL_OK) {
        return RES_ERROR;
    }
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    (void)pdrv;
    (void)buff;
    (void)sector;
    (void)count;
    /* Physical and logical safety guard: driver is strictly read-only */
    return RES_WRPRT;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    if (pdrv != 0) {
        return RES_PARERR;
    }
    if (!ol_sdmmc_is_ready()) {
        return RES_NOTRDY;
    }

    switch (cmd) {
    case CTRL_SYNC:
        return RES_OK;

    case GET_SECTOR_COUNT:
        if (buff == NULL) {
            return RES_PARERR;
        }
        *(LBA_t *)buff = (LBA_t)ol_sdmmc_get_card_info()->sector_count;
        return RES_OK;

    case GET_SECTOR_SIZE:
        if (buff == NULL) {
            return RES_PARERR;
        }
        *(WORD *)buff = 512;
        return RES_OK;

    case GET_BLOCK_SIZE:
        if (buff == NULL) {
            return RES_PARERR;
        }
        *(DWORD *)buff = 1;
        return RES_OK;

    default:
        return RES_PARERR;
    }
}

DWORD get_fattime(void)
{
    /* Fixed timestamp: 2026-01-01 00:00:00 */
    return ((DWORD)(2026 - 1980) << 25) |
           ((DWORD)1 << 21) |
           ((DWORD)1 << 16);
}
