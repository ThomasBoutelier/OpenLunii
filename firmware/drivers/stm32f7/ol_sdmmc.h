/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_sdmmc.h
 * @brief STM32F730 SDMMC2 read-only SD card driver.
 *
 * Hardware details (DOC-D):
 *   SDMMC2 on APB2 (0x40011C00)
 *   PD6:  SDMMC2_CK  (AF11, no pull)
 *   PD7:  SDMMC2_CMD (AF11, pull-up)
 *   PG9:  SDMMC2_D0  (AF11, pull-up)
 *   PG10: SDMMC2_D1  (AF11, pull-up)
 *   PG11: SDMMC2_D2  (AF10, pull-up) [NOTE: AF10 on STM32F730]
 *   PG12: SDMMC2_D3  (AF11, pull-up)
 *
 * Clocks:
 *   SDMMC2 kernel clock: 48 MHz (PLL48CLK from ol_clock PLL Q=4)
 *   Identification clock: 400 kHz (CLKDIV = 0x76)
 *   Transfer clock: 24 MHz (CLKDIV = 0x00, 4-bit bus)
 *
 * Safety:
 *   This driver is strictly READ-ONLY. Write commands (CMD24, CMD25, CMD32,
 *   CMD33, CMD38) are not implemented and cannot be issued.
 */
#ifndef OL_SDMMC_H
#define OL_SDMMC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ol_common.h"
#include "hw/ol_sd_proto.h"

/** SD card information and state. */
typedef struct {
    bool initialized;
    ol_sd_card_type_t card_type;
    uint16_t rca;
    uint32_t sector_count;
    uint64_t capacity_bytes;
    ol_sd_csd_info_t csd;
    ol_sd_cid_info_t cid;
} ol_sd_card_info_t;

/**
 * @brief Initialize SDMMC2 peripheral and identify SD card (READ-ONLY).
 *
 * Sequences CMD0, CMD8, ACMD41, CMD2, CMD3, CMD9, CMD7, ACMD6 (4-bit bus)
 * and CMD16 (for SDSC). Configures transfer clock to 24 MHz.
 *
 * @return OL_OK on success, or an ol_status_t error code.
 */
ol_status_t ol_sdmmc_init(void);

/**
 * @brief Power down SDMMC2 peripheral and reset internal driver state.
 */
void ol_sdmmc_deinit(void);

/**
 * @brief Check whether card has been successfully initialized.
 */
bool ol_sdmmc_is_ready(void);

/**
 * @brief Get card information (type, capacity, sector count, CSD, CID).
 *
 * @return Pointer to internal card info structure.
 */
const ol_sd_card_info_t *ol_sdmmc_get_card_info(void);

/**
 * @brief Read one or more 512-byte blocks from SD card (READ-ONLY).
 *
 * Uses CMD17 (single block) or CMD18 + CMD12 (multiple block) with polling
 * FIFO reads.
 *
 * @param sector Starting sector (LBA).
 * @param count  Number of 512-byte sectors to read.
 * @param dest   Destination buffer (must be at least count * 512 bytes).
 * @return OL_OK on success, or an ol_status_t error code.
 */
ol_status_t ol_sdmmc_read_blocks(uint32_t sector, uint32_t count, uint8_t *dest);

#endif /* OL_SDMMC_H */
