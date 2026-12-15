/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_sd_proto.c
 * @brief Pure SD protocol helper functions implementation.
 */
#include "hw/ol_sd_proto.h"

uint8_t ol_sd_calc_clkdiv(uint32_t kernel_hz, uint32_t target_hz)
{
    if (target_hz == 0) {
        return 255u;
    }
    /* Formula: SDMMC_CK = kernel_hz / (clkdiv + 2).
     * We require SDMMC_CK <= target_hz, which means:
     *   clkdiv + 2 >= kernel_hz / target_hz
     * Using ceiling division:
     *   div = (kernel_hz + target_hz - 1) / target_hz */
    uint32_t div = (kernel_hz + target_hz - 1u) / target_hz;
    if (div <= 2u) {
        return 0u;
    }
    uint32_t clkdiv = div - 2u;
    if (clkdiv > 255u) {
        clkdiv = 255u;
    }
    return (uint8_t)clkdiv;
}

bool ol_sd_ocr_is_ready(uint32_t ocr)
{
    return (ocr & (1u << 31)) != 0;
}

bool ol_sd_ocr_is_ccs(uint32_t ocr)
{
    return (ocr & (1u << 30)) != 0;
}

bool ol_sd_ocr_is_voltage_ok(uint32_t ocr)
{
    /* Check 2.7V - 3.6V standard SD range (bits 15..23) */
    return (ocr & 0x00FF8000u) != 0;
}

ol_status_t ol_sd_decode_r7(uint32_t r7, uint8_t check_pattern, bool *voltage_ok)
{
    uint8_t echoed_pattern = (uint8_t)(r7 & 0xFFu);
    uint8_t vhs = (uint8_t)((r7 >> 8) & 0x0Fu);

    if (voltage_ok != NULL) {
        *voltage_ok = (vhs == 0x01u);
    }

    if (echoed_pattern != check_pattern) {
        return OL_ERR_COMM;
    }
    if (vhs != 0x01u) {
        return OL_ERR_UNSUPPORTED;
    }
    return OL_OK;
}

ol_status_t ol_sd_decode_r6(uint32_t r6, uint16_t *out_rca, ol_status_t *out_status)
{
    uint16_t rca = (uint16_t)(r6 >> 16);
    uint16_t status_bits = (uint16_t)(r6 & 0xFFFFu);

    if (out_rca != NULL) {
        *out_rca = rca;
    }

    ol_status_t st = OL_OK;
    if (status_bits & (1u << 15)) {
        st = OL_ERR_CRC;           /* COM_CRC_ERROR */
    } else if (status_bits & (1u << 14)) {
        st = OL_ERR_ARG;           /* ILLEGAL_COMMAND */
    } else if (status_bits & (1u << 13)) {
        st = OL_ERR_IO;            /* ERROR */
    }

    if (out_status != NULL) {
        *out_status = st;
    }
    return st;
}

ol_status_t ol_sd_decode_r1(uint32_t r1)
{
    if ((r1 & OL_SD_R1_ERRORS_MASK) == 0) {
        return OL_OK;
    }
    if (r1 & OL_SD_R1_COM_CRC_ERROR) {
        return OL_ERR_CRC;
    }
    if (r1 & (OL_SD_R1_OUT_OF_RANGE | OL_SD_R1_ADDRESS_ERROR |
              OL_SD_R1_BLOCK_LEN_ERROR | OL_SD_R1_ILLEGAL_COMMAND)) {
        return OL_ERR_ARG;
    }
    if (r1 & OL_SD_R1_WP_VIOLATION) {
        return OL_ERR_STATE;
    }
    if (r1 & (OL_SD_R1_CARD_ECC_FAILED | OL_SD_R1_CC_ERROR | OL_SD_R1_ERROR)) {
        return OL_ERR_IO;
    }
    return OL_ERR_IO;
}

uint8_t ol_sd_r1_current_state(uint32_t r1)
{
    return (uint8_t)((r1 >> 9) & 0x0Fu);
}

const char *ol_sd_r1_state_name(uint8_t state)
{
    switch ((ol_sd_card_state_t)state) {
    case OL_SD_STATE_IDLE:  return "idle";
    case OL_SD_STATE_READY: return "ready";
    case OL_SD_STATE_IDENT: return "ident";
    case OL_SD_STATE_STBY:  return "stby";
    case OL_SD_STATE_TRAN:  return "tran";
    case OL_SD_STATE_DATA:  return "data";
    case OL_SD_STATE_RCV:   return "rcv";
    case OL_SD_STATE_PRG:   return "prg";
    case OL_SD_STATE_DIS:   return "dis";
    default:                return "unknown";
    }
}

void ol_sd_words_to_bytes(const uint32_t words[4], uint8_t bytes[16])
{
    if (words == NULL || bytes == NULL) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        bytes[i * 4 + 0] = (uint8_t)(words[i] >> 24);
        bytes[i * 4 + 1] = (uint8_t)(words[i] >> 16);
        bytes[i * 4 + 2] = (uint8_t)(words[i] >> 8);
        bytes[i * 4 + 3] = (uint8_t)(words[i]);
    }
}

void ol_sd_bytes_to_words(const uint8_t bytes[16], uint32_t words[4])
{
    if (bytes == NULL || words == NULL) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        words[i] = ((uint32_t)bytes[i * 4 + 0] << 24) |
                   ((uint32_t)bytes[i * 4 + 1] << 16) |
                   ((uint32_t)bytes[i * 4 + 2] << 8)  |
                   ((uint32_t)bytes[i * 4 + 3]);
    }
}

ol_status_t ol_sd_parse_csd(const uint8_t csd[16], ol_sd_csd_info_t *out_info)
{
    if (csd == NULL || out_info == NULL) {
        return OL_ERR_ARG;
    }

    uint8_t struct_ver = (uint8_t)((csd[0] >> 6) & 0x03u);
    out_info->csd_structure = struct_ver;
    out_info->taac = csd[1];
    out_info->nsac = csd[2];
    out_info->tran_speed = csd[3];
    out_info->ccc = (uint16_t)(((uint16_t)csd[4] << 4) | ((uint16_t)(csd[5] >> 4) & 0x0Fu));

    uint8_t r_bl_len = (uint8_t)(csd[5] & 0x0Fu);
    out_info->read_bl_len = (r_bl_len <= 11u) ? (1u << r_bl_len) : 512u;
    out_info->read_bl_partial = (csd[6] & 0x80u) != 0;
    out_info->write_blk_misalign = (csd[6] & 0x40u) != 0;
    out_info->read_blk_misalign = (csd[6] & 0x20u) != 0;
    out_info->dsr_imp = (csd[6] & 0x10u) != 0;

    if (struct_ver == 0u) {
        /* CSD Version 1.0 (Standard Capacity SDSC) */
        uint32_t c_size = (((uint32_t)(csd[6] & 0x03u)) << 10) |
                          (((uint32_t)csd[7]) << 2) |
                          ((uint32_t)(csd[8] >> 6) & 0x03u);
        uint8_t c_size_mult = (uint8_t)(((csd[9] & 0x03u) << 1) | ((csd[10] >> 7) & 0x01u));

        out_info->c_size = c_size;
        out_info->c_size_mult = c_size_mult;

        /* Capacity formula: (C_SIZE + 1) * 2^(C_SIZE_MULT + 2) * 2^(READ_BL_LEN) */
        uint64_t block_nr = (uint64_t)(c_size + 1u) * (1ULL << (c_size_mult + 2u));
        uint64_t cap_bytes = block_nr * (uint64_t)out_info->read_bl_len;
        out_info->capacity_bytes = cap_bytes;
        out_info->sector_count = (uint32_t)(cap_bytes / 512ULL);
        return OL_OK;
    }

    if (struct_ver == 1u) {
        /* CSD Version 2.0 (High Capacity SDHC / Extended Capacity SDXC) */
        uint32_t c_size = (((uint32_t)(csd[7] & 0x3Fu)) << 16) |
                          (((uint32_t)csd[8]) << 8) |
                          ((uint32_t)csd[9]);

        out_info->c_size = c_size;
        out_info->c_size_mult = 0u;
        out_info->read_bl_len = 512u; /* Fixed at 512 bytes for SDHC/SDXC */

        /* Capacity formula: (C_SIZE + 1) * 512 KiB = (C_SIZE + 1) * 524288 bytes */
        uint64_t cap_bytes = (uint64_t)(c_size + 1u) * 524288ULL;
        out_info->capacity_bytes = cap_bytes;
        out_info->sector_count = (uint32_t)((uint64_t)(c_size + 1u) * 1024ULL);
        return OL_OK;
    }

    return OL_ERR_UNSUPPORTED;
}

ol_status_t ol_sd_parse_csd_words(const uint32_t words[4], ol_sd_csd_info_t *out_info)
{
    uint8_t csd_bytes[16];
    ol_sd_words_to_bytes(words, csd_bytes);
    return ol_sd_parse_csd(csd_bytes, out_info);
}

ol_status_t ol_sd_parse_cid(const uint8_t cid[16], ol_sd_cid_info_t *out_info)
{
    if (cid == NULL || out_info == NULL) {
        return OL_ERR_ARG;
    }

    out_info->mid = cid[0];
    out_info->oid[0] = (char)cid[1];
    out_info->oid[1] = (char)cid[2];
    out_info->oid[2] = '\0';

    for (int i = 0; i < 5; i++) {
        out_info->pnm[i] = (char)cid[3 + i];
    }
    out_info->pnm[5] = '\0';

    out_info->prv_major = (uint8_t)((cid[8] >> 4) & 0x0Fu);
    out_info->prv_minor = (uint8_t)(cid[8] & 0x0Fu);

    out_info->psn = ((uint32_t)cid[9] << 24) |
                    ((uint32_t)cid[10] << 16) |
                    ((uint32_t)cid[11] << 8)  |
                    ((uint32_t)cid[12]);

    /* MDT: Manufacturing date in bits 19:8.
     * cid[13] bits 3:0 = Year offset (bits 19:16)
     * cid[14] bits 7:4 = Year offset (bits 15:12)
     * cid[14] bits 3:0 = Month (1..12, bits 11:8) */
    uint16_t year_offset = (((uint16_t)(cid[13] & 0x0Fu)) << 4) |
                           ((uint16_t)((cid[14] >> 4) & 0x0Fu));
    out_info->mdt_year = (uint16_t)(2000u + year_offset);
    out_info->mdt_month = (uint8_t)(cid[14] & 0x0Fu);

    return OL_OK;
}

ol_status_t ol_sd_parse_cid_words(const uint32_t words[4], ol_sd_cid_info_t *out_info)
{
    uint8_t cid_bytes[16];
    ol_sd_words_to_bytes(words, cid_bytes);
    return ol_sd_parse_cid(cid_bytes, out_info);
}

const char *ol_sd_mid_name(uint8_t mid)
{
    switch (mid) {
    case 0x01: return "Panasonic";
    case 0x02: return "Toshiba";
    case 0x03: return "SanDisk";
    case 0x11: return "Toshiba";
    case 0x13: return "Kingston";
    case 0x15: return "Samsung";
    case 0x1B: return "Samsung";
    case 0x1D: return "Corsair";
    case 0x27: return "Phison";
    case 0x28: return "Lexar";
    case 0x31: return "Silicon Power";
    case 0x74: return "Transcend";
    case 0x82: return "Sony";
    default:   return "Unknown";
    }
}

const char *ol_sd_card_type_name(ol_sd_card_type_t type)
{
    switch (type) {
    case OL_SD_CARD_TYPE_SDHC_SDXC: return "SDHC/SDXC";
    case OL_SD_CARD_TYPE_SDSC_V2:   return "SDSC v2";
    case OL_SD_CARD_TYPE_SDSC_V1:   return "SDSC v1";
    default:                        return "Unknown";
    }
}
