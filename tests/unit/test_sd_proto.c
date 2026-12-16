/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file test_sd_proto.c
 * @brief Unit tests for pure SD protocol helpers (R1/R6/R7, OCR, CSD, CID, CLKDIV).
 */
#include "hw/ol_sd_proto.h"
#include "ol_test.h"

/* --- CLKDIV Tests --- */

OL_TEST(sd_clkdiv_48mhz_to_400khz_ident)
{
    /* Identification frequency: 400 kHz from 48 MHz kernel clock.
     * Formula: 48,000,000 / (118 + 2) = 400,000 Hz -> CLKDIV = 118 = 0x76. */
    uint8_t div = ol_sd_calc_clkdiv(48000000u, 400000u);
    OL_CHECK_EQ_INT(div, 0x76u);

    uint32_t resulting_clk = 48000000u / ((uint32_t)div + 2u);
    OL_CHECK_EQ_INT(resulting_clk, 400000u);
}

OL_TEST(sd_clkdiv_48mhz_to_24mhz_transfer)
{
    /* Transfer frequency: 24 MHz from 48 MHz kernel clock.
     * Formula: 48,000,000 / (0 + 2) = 24,000,000 Hz -> CLKDIV = 0. */
    uint8_t div = ol_sd_calc_clkdiv(48000000u, 24000000u);
    OL_CHECK_EQ_INT(div, 0u);

    uint32_t resulting_clk = 48000000u / ((uint32_t)div + 2u);
    OL_CHECK_EQ_INT(resulting_clk, 24000000u);
}

OL_TEST(sd_clkdiv_frequencies_and_bounds)
{
    /* When target is 25 MHz (standard SD clock), 48/(0+2) = 24 MHz <= 25 MHz */
    uint8_t div25 = ol_sd_calc_clkdiv(48000000u, 25000000u);
    OL_CHECK_EQ_INT(div25, 0u);

    /* Target 1 MHz: div = (48M + 1M - 1) / 1M = 48 -> clkdiv = 46.
     * Resulting clock: 48 / 48 = 1 MHz. */
    uint8_t div1m = ol_sd_calc_clkdiv(48000000u, 1000000u);
    OL_CHECK_EQ_INT(div1m, 46u);
    OL_CHECK_EQ_INT(48000000u / (46u + 2u), 1000000u);

    /* Target 0 Hz should safely return max divider */
    OL_CHECK_EQ_INT(ol_sd_calc_clkdiv(48000000u, 0u), 255u);

    /* Target >= kernel clock should return 0 */
    OL_CHECK_EQ_INT(ol_sd_calc_clkdiv(48000000u, 48000000u), 0u);
    OL_CHECK_EQ_INT(ol_sd_calc_clkdiv(48000000u, 100000000u), 0u);
}

/* --- OCR Tests --- */

OL_TEST(sd_ocr_ready_and_ccs_flags)
{
    /* Busy card (bit 31 = 0) */
    OL_CHECK(!ol_sd_ocr_is_ready(0x00FF8000u));

    /* Ready SDSC card (bit 31 = 1, bit 30 = 0) */
    uint32_t ocr_sdsc = 0x80FF8000u;
    OL_CHECK(ol_sd_ocr_is_ready(ocr_sdsc));
    OL_CHECK(!ol_sd_ocr_is_ccs(ocr_sdsc));
    OL_CHECK(ol_sd_ocr_is_voltage_ok(ocr_sdsc));

    /* Ready SDHC/SDXC card (bit 31 = 1, bit 30 = 1) */
    uint32_t ocr_sdhc = 0xC0FF8000u;
    OL_CHECK(ol_sd_ocr_is_ready(ocr_sdhc));
    OL_CHECK(ol_sd_ocr_is_ccs(ocr_sdhc));
    OL_CHECK(ol_sd_ocr_is_voltage_ok(ocr_sdhc));

    /* Low voltage only card without 3.3V range */
    uint32_t ocr_low_volt = 0x80000080u;
    OL_CHECK(!ol_sd_ocr_is_voltage_ok(ocr_low_volt));
}

/* --- R7 / R6 / R1 Response Tests --- */

OL_TEST(sd_r7_decode)
{
    bool volt_ok = false;
    /* Normal CMD8 response: pattern 0xAA, VHS = 0x1 (2.7-3.6V) */
    uint32_t r7_valid = 0x000001AAu;
    OL_CHECK_EQ_INT(ol_sd_decode_r7(r7_valid, 0xAAu, &volt_ok), OL_OK);
    OL_CHECK(volt_ok);

    /* Mismatched pattern */
    uint32_t r7_bad_pattern = 0x00000155u;
    OL_CHECK_EQ_INT(ol_sd_decode_r7(r7_bad_pattern, 0xAAu, &volt_ok), OL_ERR_COMM);

    /* Unsupported voltage range (VHS != 1) */
    uint32_t r7_bad_volt = 0x000002AAu;
    OL_CHECK_EQ_INT(ol_sd_decode_r7(r7_bad_volt, 0xAAu, &volt_ok), OL_ERR_UNSUPPORTED);
    OL_CHECK(!volt_ok);
}

OL_TEST(sd_r6_decode)
{
    uint16_t rca = 0;
    ol_status_t st = OL_OK;

    /* Successful CMD3 response: RCA = 0xABCD, status = 0 */
    uint32_t r6_valid = 0xABCD0000u;
    OL_CHECK_EQ_INT(ol_sd_decode_r6(r6_valid, &rca, &st), OL_OK);
    OL_CHECK_EQ_INT(rca, 0xABCDu);
    OL_CHECK_EQ_INT(st, OL_OK);

    /* Error bit 15: CRC error */
    uint32_t r6_crc = 0x12348000u;
    OL_CHECK_EQ_INT(ol_sd_decode_r6(r6_crc, &rca, &st), OL_ERR_CRC);
    OL_CHECK_EQ_INT(rca, 0x1234u);
    OL_CHECK_EQ_INT(st, OL_ERR_CRC);

    /* Error bit 14: Illegal command */
    uint32_t r6_cmd = 0x12344000u;
    OL_CHECK_EQ_INT(ol_sd_decode_r6(r6_cmd, &rca, &st), OL_ERR_ARG);
    OL_CHECK_EQ_INT(st, OL_ERR_ARG);
}

OL_TEST(sd_r1_decode_and_states)
{
    /* Clean status in TRAN state (4), ready for data (bit 8 = 1) */
    uint32_t r1_clean = (4u << 9) | (1u << 8);
    OL_CHECK_EQ_INT(ol_sd_decode_r1(r1_clean), OL_OK);
    OL_CHECK_EQ_INT(ol_sd_r1_current_state(r1_clean), 4u);
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(ol_sd_r1_current_state(r1_clean)), "tran");

    /* Status with COM_CRC_ERROR */
    uint32_t r1_crc = r1_clean | OL_SD_R1_COM_CRC_ERROR;
    OL_CHECK_EQ_INT(ol_sd_decode_r1(r1_crc), OL_ERR_CRC);

    /* Status with OUT_OF_RANGE or ILLEGAL_COMMAND */
    uint32_t r1_arg = r1_clean | OL_SD_R1_OUT_OF_RANGE;
    OL_CHECK_EQ_INT(ol_sd_decode_r1(r1_arg), OL_ERR_ARG);
    uint32_t r1_illegal = r1_clean | OL_SD_R1_ILLEGAL_COMMAND;
    OL_CHECK_EQ_INT(ol_sd_decode_r1(r1_illegal), OL_ERR_ARG);

    /* Status with WP_VIOLATION */
    uint32_t r1_wp = r1_clean | OL_SD_R1_WP_VIOLATION;
    OL_CHECK_EQ_INT(ol_sd_decode_r1(r1_wp), OL_ERR_STATE);

    /* Status with CARD_ECC_FAILED or CC_ERROR */
    uint32_t r1_ecc = r1_clean | OL_SD_R1_CARD_ECC_FAILED;
    OL_CHECK_EQ_INT(ol_sd_decode_r1(r1_ecc), OL_ERR_IO);

    /* State names */
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(0), "idle");
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(1), "ready");
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(2), "ident");
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(3), "stby");
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(4), "tran");
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(5), "data");
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(6), "rcv");
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(7), "prg");
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(8), "dis");
    OL_CHECK_EQ_STR(ol_sd_r1_state_name(9), "unknown");
}

/* --- CSD v2.0 (SDHC / SDXC) Tests --- */

OL_TEST(sd_csd_v2_sandisk_16gb)
{
    /* Real CSD v2.0 captured from a SanDisk Ultra 16 GB SDHC card.
     * CSD_STRUCTURE = 01b (CSD v2.0)
     * C_SIZE = 0x00737F = 29567
     * Capacity = (29567 + 1) * 512 KiB = 15,502,147,584 bytes (~14.4 GiB)
     * Sectors = 30,277,632 */
    static const uint8_t csd_sandisk_16g[16] = {
        0x40, 0x0E, 0x00, 0x32, 0x5B, 0x59, 0x00, 0x00,
        0x73, 0x7F, 0x7F, 0x80, 0x0A, 0x40, 0x00, 0x7B
    };

    ol_sd_csd_info_t info;
    OL_CHECK_EQ_INT(ol_sd_parse_csd(csd_sandisk_16g, &info), OL_OK);

    OL_CHECK_EQ_INT(info.csd_structure, 1u);
    OL_CHECK_EQ_INT(info.read_bl_len, 512u);
    OL_CHECK_EQ_INT(info.c_size, 29567u);
    OL_CHECK_EQ_INT(info.sector_count, 30277632u);
    OL_CHECK(info.capacity_bytes == 15502147584ULL);

    /* Also verify register words conversion */
    uint32_t words[4];
    ol_sd_bytes_to_words(csd_sandisk_16g, words);
    ol_sd_csd_info_t info2;
    OL_CHECK_EQ_INT(ol_sd_parse_csd_words(words, &info2), OL_OK);
    OL_CHECK_EQ_INT(info2.sector_count, 30277632u);
    OL_CHECK(info2.capacity_bytes == 15502147584ULL);
}

OL_TEST(sd_csd_v2_32gb)
{
    /* CSD v2.0 for a typical 32 GB SDHC card:
     * C_SIZE = 61055 = 0x00EE7F
     * Capacity = (61055 + 1) * 512 KiB = 32,010,928,128 bytes
     * Sectors = 61056 * 1024 = 62,521,344 */
    static const uint8_t csd_32g[16] = {
        0x40, 0x0E, 0x00, 0x32, 0x5B, 0x59, 0x00, 0x00,
        0xEE, 0x7F, 0x7F, 0x80, 0x0A, 0x40, 0x00, 0x01
    };

    ol_sd_csd_info_t info;
    OL_CHECK_EQ_INT(ol_sd_parse_csd(csd_32g, &info), OL_OK);
    OL_CHECK_EQ_INT(info.csd_structure, 1u);
    OL_CHECK_EQ_INT(info.c_size, 61055u);
    OL_CHECK_EQ_INT(info.sector_count, 62521344u);
    OL_CHECK(info.capacity_bytes == 32010928128ULL);
}

/* --- CSD v1.0 (SDSC) Tests --- */

OL_TEST(sd_csd_v1_sdsc_512mb)
{
    /* CSD v1.0 from SD Physical Layer Simplified Spec example:
     * CSD_STRUCTURE = 00b (v1.0)
     * READ_BL_LEN = 9 (512 bytes) -> csd[5] & 0x0F = 9
     * C_SIZE = 1999 (0x7CF)
     *   csd[6] & 0x03 = 1 -> (1 << 10) = 1024
     *   csd[7] = 0xF3 = 243 -> (243 << 2) = 972
     *   (csd[8] >> 6) & 3 = 3 -> 1024 + 972 + 3 = 1999
     * C_SIZE_MULT = 7
     *   csd[9] & 0x03 = 3 -> (3 << 1) = 6
     *   csd[10] >> 7 = 1 -> 6 + 1 = 7
     * Capacity = (1999 + 1) * 2^(7 + 2) * 512 = 2000 * 512 * 512 = 524,288,000 bytes
     * Sectors = 1,024,000 */
    static const uint8_t csd_v1_512m[16] = {
        0x00, 0x26, 0x00, 0x32, 0x5F, 0x59, 0x01, 0xF3,
        0xC0, 0xFF, 0x80, 0x80, 0x0A, 0x40, 0x00, 0x01
    };

    ol_sd_csd_info_t info;
    OL_CHECK_EQ_INT(ol_sd_parse_csd(csd_v1_512m, &info), OL_OK);
    OL_CHECK_EQ_INT(info.csd_structure, 0u);
    OL_CHECK_EQ_INT(info.read_bl_len, 512u);
    OL_CHECK_EQ_INT(info.c_size, 1999u);
    OL_CHECK_EQ_INT(info.c_size_mult, 7u);
    OL_CHECK(info.capacity_bytes == 524288000ULL);
    OL_CHECK_EQ_INT(info.sector_count, 1024000u);
}

OL_TEST(sd_csd_invalid_and_args)
{
    ol_sd_csd_info_t info;
    OL_CHECK_EQ_INT(ol_sd_parse_csd(NULL, &info), OL_ERR_ARG);
    static const uint8_t csd_zero[16] = { 0 };
    OL_CHECK_EQ_INT(ol_sd_parse_csd(csd_zero, NULL), OL_ERR_ARG);

    /* Reserved CSD structure version 2 (10b) */
    static const uint8_t csd_reserved[16] = { 0x80, 0x00 };
    OL_CHECK_EQ_INT(ol_sd_parse_csd(csd_reserved, &info), OL_ERR_UNSUPPORTED);
}

/* --- CID Tests --- */

OL_TEST(sd_cid_parse_sandisk)
{
    /* Synthetic CID with SanDisk manufacturer ID 0x03, "SD", "SL16G", rev 8.0, 2021/03 */
    static const uint8_t cid_data[16] = {
        0x03, 'S', 'D', 'S', 'L', '1', '6', 'G',
        0x80, 0x12, 0x34, 0x56, 0x78, 0x01, 0x53, 0x99
    };

    ol_sd_cid_info_t cid;
    OL_CHECK_EQ_INT(ol_sd_parse_cid(cid_data, &cid), OL_OK);
    OL_CHECK_EQ_INT(cid.mid, 0x03u);
    OL_CHECK_EQ_STR(cid.oid, "SD");
    OL_CHECK_EQ_STR(cid.pnm, "SL16G");
    OL_CHECK_EQ_INT(cid.prv_major, 8u);
    OL_CHECK_EQ_INT(cid.prv_minor, 0u);
    OL_CHECK_EQ_INT(cid.psn, 0x12345678u);
    OL_CHECK_EQ_INT(cid.mdt_year, 2021u);
    OL_CHECK_EQ_INT(cid.mdt_month, 3u);
    OL_CHECK_EQ_STR(ol_sd_mid_name(cid.mid), "SanDisk");

    /* Also test register words conversion */
    uint32_t words[4];
    ol_sd_bytes_to_words(cid_data, words);
    ol_sd_cid_info_t cid2;
    OL_CHECK_EQ_INT(ol_sd_parse_cid_words(words, &cid2), OL_OK);
    OL_CHECK_EQ_INT(cid2.mid, 0x03u);
    OL_CHECK_EQ_STR(cid2.pnm, "SL16G");
    OL_CHECK_EQ_INT(cid2.psn, 0x12345678u);
}

OL_TEST(sd_manufacturer_names_and_card_types)
{
    OL_CHECK_EQ_STR(ol_sd_mid_name(0x01), "Panasonic");
    OL_CHECK_EQ_STR(ol_sd_mid_name(0x02), "Toshiba");
    OL_CHECK_EQ_STR(ol_sd_mid_name(0x03), "SanDisk");
    OL_CHECK_EQ_STR(ol_sd_mid_name(0x1B), "Samsung");
    OL_CHECK_EQ_STR(ol_sd_mid_name(0x27), "Phison");
    OL_CHECK_EQ_STR(ol_sd_mid_name(0x74), "Transcend");
    OL_CHECK_EQ_STR(ol_sd_mid_name(0xFF), "Unknown");

    OL_CHECK_EQ_STR(ol_sd_card_type_name(OL_SD_CARD_TYPE_SDHC_SDXC), "SDHC/SDXC");
    OL_CHECK_EQ_STR(ol_sd_card_type_name(OL_SD_CARD_TYPE_SDSC_V2), "SDSC v2");
    OL_CHECK_EQ_STR(ol_sd_card_type_name(OL_SD_CARD_TYPE_SDSC_V1), "SDSC v1");
    OL_CHECK_EQ_STR(ol_sd_card_type_name(OL_SD_CARD_TYPE_UNKNOWN), "Unknown");
}

int main(void)
{
    return OL_RUN(
        sd_clkdiv_48mhz_to_400khz_ident,
        sd_clkdiv_48mhz_to_24mhz_transfer,
        sd_clkdiv_frequencies_and_bounds,
        sd_ocr_ready_and_ccs_flags,
        sd_r7_decode,
        sd_r6_decode,
        sd_r1_decode_and_states,
        sd_csd_v2_sandisk_16gb,
        sd_csd_v2_32gb,
        sd_csd_v1_sdsc_512mb,
        sd_csd_invalid_and_args,
        sd_cid_parse_sandisk,
        sd_manufacturer_names_and_card_types
    );
}
