/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_sd_proto.h
 * @brief Pure SD protocol definitions and helper functions (R1/R6/R7, OCR, CSD, CID, CLKDIV).
 *
 * This module is independent of hardware registers and compiles for both host
 * unit tests and the STM32F7 target.
 *
 * References:
 *   - SD Specifications Part 1 Physical Layer Simplified Specification (Version 9.00 / 2.00)
 *   - STM32F730 Reference Manual (RM0431), Section 35: SDMMC interface
 */
#ifndef OL_SD_PROTO_H
#define OL_SD_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ol_common.h"

/** SD card classification based on capacity and specification version. */
typedef enum {
    OL_SD_CARD_TYPE_UNKNOWN = 0,
    OL_SD_CARD_TYPE_SDSC_V1 = 1,    /**< Standard Capacity (<= 2 GB), SD 1.x (byte addressing) */
    OL_SD_CARD_TYPE_SDSC_V2 = 2,    /**< Standard Capacity (<= 2 GB), SD 2.0+ (byte addressing) */
    OL_SD_CARD_TYPE_SDHC_SDXC = 3,  /**< High / Extended Capacity (2 GB .. 2 TB), block addressing */
} ol_sd_card_type_t;

/** SD Card State (bits 12:9 in R1 response). */
typedef enum {
    OL_SD_STATE_IDLE  = 0,
    OL_SD_STATE_READY = 1,
    OL_SD_STATE_IDENT = 2,
    OL_SD_STATE_STBY  = 3,
    OL_SD_STATE_TRAN  = 4,
    OL_SD_STATE_DATA  = 5,
    OL_SD_STATE_RCV   = 6,
    OL_SD_STATE_PRG   = 7,
    OL_SD_STATE_DIS   = 8,
} ol_sd_card_state_t;

/** R1 response status error mask (all standard card error flags). */
#define OL_SD_R1_OUT_OF_RANGE      (1u << 31)
#define OL_SD_R1_ADDRESS_ERROR     (1u << 30)
#define OL_SD_R1_BLOCK_LEN_ERROR   (1u << 29)
#define OL_SD_R1_ERASE_SEQ_ERROR   (1u << 28)
#define OL_SD_R1_ERASE_PARAM       (1u << 27)
#define OL_SD_R1_WP_VIOLATION      (1u << 26)
#define OL_SD_R1_CARD_IS_LOCKED    (1u << 25)
#define OL_SD_R1_LOCK_UNLOCK_FAIL  (1u << 24)
#define OL_SD_R1_COM_CRC_ERROR     (1u << 23)
#define OL_SD_R1_ILLEGAL_COMMAND   (1u << 22)
#define OL_SD_R1_CARD_ECC_FAILED   (1u << 21)
#define OL_SD_R1_CC_ERROR          (1u << 20)
#define OL_SD_R1_ERROR             (1u << 19)
#define OL_SD_R1_CSD_OVERWRITE     (1u << 16)
#define OL_SD_R1_WP_ERASE_SKIP     (1u << 15)
#define OL_SD_R1_CARD_ECC_DISABLED (1u << 14)
#define OL_SD_R1_ERASE_RESET       (1u << 13)
#define OL_SD_R1_READY_FOR_DATA    (1u << 8)
#define OL_SD_R1_APP_CMD           (1u << 5)
#define OL_SD_R1_AKE_SEQ_ERROR     (1u << 3)

/** Combined error bits mask for R1 response. */
#define OL_SD_R1_ERRORS_MASK \
    (OL_SD_R1_OUT_OF_RANGE | OL_SD_R1_ADDRESS_ERROR | OL_SD_R1_BLOCK_LEN_ERROR | \
     OL_SD_R1_ERASE_SEQ_ERROR | OL_SD_R1_ERASE_PARAM | OL_SD_R1_WP_VIOLATION | \
     OL_SD_R1_LOCK_UNLOCK_FAIL | OL_SD_R1_COM_CRC_ERROR | OL_SD_R1_ILLEGAL_COMMAND | \
     OL_SD_R1_CARD_ECC_FAILED | OL_SD_R1_CC_ERROR | OL_SD_R1_ERROR | \
     OL_SD_R1_CSD_OVERWRITE | OL_SD_R1_AKE_SEQ_ERROR)

/** Parsed SD Card Specific Data (CSD). */
typedef struct {
    uint8_t csd_structure;      /**< 0 = CSD v1.0 (SDSC), 1 = CSD v2.0 (SDHC/SDXC) */
    uint8_t taac;               /**< Asynchronous read access time */
    uint8_t nsac;               /**< Worst-case clock-dependent access time */
    uint8_t tran_speed;         /**< Max data transfer rate */
    uint16_t ccc;               /**< Card command classes */
    uint32_t read_bl_len;       /**< Max read block length in bytes (typically 512) */
    uint32_t c_size;            /**< Raw device size field */
    uint8_t c_size_mult;        /**< Device size multiplier (v1 only) */
    uint32_t sector_count;      /**< Total capacity in 512-byte sectors */
    uint64_t capacity_bytes;    /**< Total capacity in bytes */
    bool read_bl_partial;       /**< Partial block reads allowed */
    bool write_blk_misalign;    /**< Write block misalignment allowed */
    bool read_blk_misalign;     /**< Read block misalignment allowed */
    bool dsr_imp;               /**< DSR implemented */
} ol_sd_csd_info_t;

/** Parsed SD Card Identification (CID). */
typedef struct {
    uint8_t mid;                /**< Manufacturer ID */
    char oid[3];                /**< OEM/Application ID (2 ASCII chars + null terminator) */
    char pnm[6];                /**< Product Name (5 ASCII chars + null terminator) */
    uint8_t prv_major;          /**< Product revision major (e.g. 2 in "2.5") */
    uint8_t prv_minor;          /**< Product revision minor (e.g. 5 in "2.5") */
    uint32_t psn;               /**< Product serial number (32-bit binary) */
    uint16_t mdt_year;          /**< Manufacturing year (e.g. 2021) */
    uint8_t mdt_month;          /**< Manufacturing month (1..12) */
} ol_sd_cid_info_t;

/**
 * @brief Compute STM32F7 SDMMC CLKDIV register value for a given target frequency.
 *
 * Formula: SDMMC_CK = kernel_hz / (CLKDIV + 2) when BYPASS = 0.
 * To ensure SDMMC_CK <= target_hz, CLKDIV is rounded up.
 *
 * @param kernel_hz Kernel clock frequency feeding SDMMC (e.g. 48,000,000 Hz).
 * @param target_hz Maximum allowed output clock frequency (e.g. 400,000 or 24,000,000 Hz).
 * @return Register value for SDMMC_CLKCR.CLKDIV field (0..255).
 */
uint8_t ol_sd_calc_clkdiv(uint32_t kernel_hz, uint32_t target_hz);

/**
 * @brief Check if SD card is ready from OCR register (bit 31).
 */
bool ol_sd_ocr_is_ready(uint32_t ocr);

/**
 * @brief Check if SD card is High Capacity / Extended Capacity (CCS bit 30 in OCR).
 */
bool ol_sd_ocr_is_ccs(uint32_t ocr);

/**
 * @brief Check if OCR reports support for 2.7V - 3.6V voltage range.
 */
bool ol_sd_ocr_is_voltage_ok(uint32_t ocr);

/**
 * @brief Decode CMD8 (SEND_IF_COND) R7 response.
 *
 * @param r7 Response word from CMD8.
 * @param check_pattern Expected check pattern sent in command (e.g. 0xAA).
 * @param voltage_ok Set to true if card accepted 2.7-3.6V (VHS = 0x1).
 * @return OL_OK on valid match, OL_ERR_FORMAT on mismatch.
 */
ol_status_t ol_sd_decode_r7(uint32_t r7, uint8_t check_pattern, bool *voltage_ok);

/**
 * @brief Decode CMD3 (SEND_RELATIVE_ADDR) R6 response.
 *
 * @param r6 Response word from CMD3.
 * @param out_rca Extracted Relative Card Address (bits 31:16).
 * @param out_status Decoded card status.
 * @return OL_OK on success, or distinct error status.
 */
ol_status_t ol_sd_decode_r6(uint32_t r6, uint16_t *out_rca, ol_status_t *out_status);

/**
 * @brief Decode R1 response card status bits into an ol_status_t error code.
 *
 * @param r1 32-bit card status word.
 * @return OL_OK if no error bits set, or specific OL_ERR_* on error.
 */
ol_status_t ol_sd_decode_r1(uint32_t r1);

/**
 * @brief Extract the 4-bit current state from an R1 card status word.
 */
uint8_t ol_sd_r1_current_state(uint32_t r1);

/**
 * @brief Return human-readable string for card state (e.g. "tran", "stby").
 */
const char *ol_sd_r1_state_name(uint8_t state);

/**
 * @brief Parse a 16-byte raw CSD array (big-endian as sent over SD bus).
 *
 * @param csd 16-byte raw CSD buffer.
 * @param out_info Destination struct for decoded fields.
 * @return OL_OK on success, OL_ERR_FORMAT on invalid structure or reserved version.
 */
ol_status_t ol_sd_parse_csd(const uint8_t csd[16], ol_sd_csd_info_t *out_info);

/**
 * @brief Parse CSD from four 32-bit STM32 SDMMC response registers (RESP1..RESP4).
 */
ol_status_t ol_sd_parse_csd_words(const uint32_t words[4], ol_sd_csd_info_t *out_info);

/**
 * @brief Parse a 16-byte raw CID array.
 *
 * @param cid 16-byte raw CID buffer.
 * @param out_info Destination struct for decoded fields.
 * @return OL_OK on success, OL_ERR_FORMAT on invalid parameters.
 */
ol_status_t ol_sd_parse_cid(const uint8_t cid[16], ol_sd_cid_info_t *out_info);

/**
 * @brief Parse CID from four 32-bit STM32 SDMMC response registers (RESP1..RESP4).
 */
ol_status_t ol_sd_parse_cid_words(const uint32_t words[4], ol_sd_cid_info_t *out_info);

/**
 * @brief Look up well-known SD manufacturer name from Manufacturer ID (MID).
 *
 * @param mid Manufacturer ID byte.
 * @return Manufacturer string (e.g. "SanDisk", "Samsung") or "Unknown".
 */
const char *ol_sd_mid_name(uint8_t mid);

/**
 * @brief Convert 4 STM32 response register words to a 16-byte big-endian array.
 */
void ol_sd_words_to_bytes(const uint32_t words[4], uint8_t bytes[16]);

/**
 * @brief Convert a 16-byte big-endian array to 4 STM32 response register words.
 */
void ol_sd_bytes_to_words(const uint8_t bytes[16], uint32_t words[4]);

/**
 * @brief Return string name for card type (e.g. "SDHC/SDXC", "SDSC v2").
 */
const char *ol_sd_card_type_name(ol_sd_card_type_t type);

#endif /* OL_SD_PROTO_H */
