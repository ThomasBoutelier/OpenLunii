/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_sdmmc.c
 * @brief STM32F730 SDMMC2 read-only SD card driver implementation.
 */
#include <string.h>

#include "bsp.h"
#include "ol_sdmmc.h"
#include "stm32f7xx.h"

/** Maximum command response loop timeout in CPU cycles (~10-20 ms). */
#define OL_SDMMC_CMD_TIMEOUT_CYCLES 500000u

/** Static driver state. */
static ol_sd_card_info_t s_card_info;

static void sdmmc_gpio_init(void)
{
    ol_gpio_enable_port(GPIOD);
    ol_gpio_enable_port(GPIOG);

    /* PD6: SDMMC2_CK, AF11, no pull, very high speed */
    ol_gpio_af(GPIOD, 6, 11);
    GPIOD->PUPDR &= ~(3UL << (2 * 6));
    GPIOD->OSPEEDR |= (3UL << (2 * 6));

    /* PD7: SDMMC2_CMD, AF11, pull-up, very high speed */
    ol_gpio_af(GPIOD, 7, 11);
    GPIOD->PUPDR = (GPIOD->PUPDR & ~(3UL << (2 * 7))) | (1UL << (2 * 7));
    GPIOD->OSPEEDR |= (3UL << (2 * 7));

    /* PG9: SDMMC2_D0, AF11, pull-up, very high speed */
    ol_gpio_af(GPIOG, 9, 11);
    GPIOG->PUPDR = (GPIOG->PUPDR & ~(3UL << (2 * 9))) | (1UL << (2 * 9));
    GPIOG->OSPEEDR |= (3UL << (2 * 9));

    /* PG10: SDMMC2_D1, AF11, pull-up, very high speed */
    ol_gpio_af(GPIOG, 10, 11);
    GPIOG->PUPDR = (GPIOG->PUPDR & ~(3UL << (2 * 10))) | (1UL << (2 * 10));
    GPIOG->OSPEEDR |= (3UL << (2 * 10));

    /* PG11: SDMMC2_D2, AF10 (STM32F730 alternate function note), pull-up, very high speed */
    ol_gpio_af(GPIOG, 11, 10);
    GPIOG->PUPDR = (GPIOG->PUPDR & ~(3UL << (2 * 11))) | (1UL << (2 * 11));
    GPIOG->OSPEEDR |= (3UL << (2 * 11));

    /* PG12: SDMMC2_D3, AF11, pull-up, very high speed */
    ol_gpio_af(GPIOG, 12, 11);
    GPIOG->PUPDR = (GPIOG->PUPDR & ~(3UL << (2 * 12))) | (1UL << (2 * 12));
    GPIOG->OSPEEDR |= (3UL << (2 * 12));
}

static ol_status_t sdmmc_send_cmd(uint32_t cmd_idx, uint32_t arg, uint32_t wait_resp)
{
    /* Clear status flags */
    SDMMC2->ICR = 0xFFFFFFFFu;

    SDMMC2->ARG = arg;
    SDMMC2->CMD = (cmd_idx & SDMMC_CMD_CMDINDEX_Msk) |
                  ((wait_resp << SDMMC_CMD_WAITRESP_Pos) & SDMMC_CMD_WAITRESP_Msk) |
                  SDMMC_CMD_CPSMEN;

    uint32_t timeout = OL_SDMMC_CMD_TIMEOUT_CYCLES;

    if (wait_resp == 0u) {
        /* No response expected */
        while (!(SDMMC2->STA & SDMMC_STA_CMDSENT)) {
            if (--timeout == 0) {
                return OL_ERR_TIMEOUT;
            }
        }
        SDMMC2->ICR = SDMMC_ICR_CMDSENTC;
        return OL_OK;
    }

    while (1) {
        uint32_t sta = SDMMC2->STA;
        if (sta & SDMMC_STA_CTIMEOUT) {
            SDMMC2->ICR = SDMMC_ICR_CTIMEOUTC;
            return OL_ERR_TIMEOUT;
        }
        if (sta & SDMMC_STA_CCRCFAIL) {
            SDMMC2->ICR = SDMMC_ICR_CCRCFAILC;
            /* ACMD41 response (R3) does not have a CRC field */
            if (cmd_idx == 41u) {
                return OL_OK;
            }
            return OL_ERR_CRC;
        }
        if (sta & SDMMC_STA_CMDREND) {
            SDMMC2->ICR = SDMMC_ICR_CMDRENDC;
            return OL_OK;
        }
        if (--timeout == 0) {
            return OL_ERR_TIMEOUT;
        }
    }
}

static ol_status_t sdmmc_send_app_cmd(uint16_t rca, uint32_t cmd_idx, uint32_t arg, uint32_t wait_resp)
{
    /* CMD55: APP_CMD to signal subsequent command is an application-specific command */
    ol_status_t st = sdmmc_send_cmd(55u, (uint32_t)rca << 16, 1u);
    if (st != OL_OK) {
        return st;
    }
    ol_status_t r1_st = ol_sd_decode_r1(SDMMC2->RESP1);
    if (r1_st != OL_OK) {
        return r1_st;
    }
    return sdmmc_send_cmd(cmd_idx, arg, wait_resp);
}

ol_status_t ol_sdmmc_init(void)
{
    memset(&s_card_info, 0, sizeof(s_card_info));

    /* 1. Configure dedicated 48 MHz kernel clock source in DCKCFGR2:
     *    CK48MSEL = 0 (PLL48CLK via PLL Q=4),
     *    SDMMC2SEL = 0 (48 MHz clock selected). */
    RCC->DCKCFGR2 &= ~(RCC_DCKCFGR2_CK48MSEL | RCC_DCKCFGR2_SDMMC2SEL);

    /* 2. Enable SDMMC2 clock on APB2 */
    RCC->APB2ENR |= RCC_APB2ENR_SDMMC2EN;
    (void)RCC->APB2ENR;

    /* 3. Reset SDMMC2 peripheral */
    RCC->APB2RSTR |= RCC_APB2RSTR_SDMMC2RST;
    (void)RCC->APB2RSTR;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_SDMMC2RST;
    (void)RCC->APB2RSTR;

    /* 4. Configure GPIO pins (PD6, PD7, PG9..PG12) */
    sdmmc_gpio_init();

    /* 5. Set identification clock: 400 kHz
     *    Formula: 48 MHz / (118 + 2) = 400 kHz -> CLKDIV = 0x76 (118).
     *    1-bit bus, rising edge, no bypass, no power save, no HW flow control. */
    SDMMC2->CLKCR = (0x76u << SDMMC_CLKCR_CLKDIV_Pos) | SDMMC_CLKCR_CLKEN;

    /* 6. Power on peripheral */
    SDMMC2->POWER = SDMMC_POWER_PWRCTRL; /* 11b = Power-on */

    /* Wait at least 74 clock cycles (~200 µs at 400 kHz) for card power ramp-up */
    ol_bsp_delay_ms(5);

    /* 7. CMD0: Reset card to IDLE state (no response) */
    ol_status_t st = sdmmc_send_cmd(0u, 0u, 0u);
    if (st != OL_OK) {
        return st;
    }
    ol_bsp_delay_ms(2);

    /* 8. CMD8: Check operating condition (2.7-3.6V, check pattern 0xAA) */
    bool is_v2 = false;
    st = sdmmc_send_cmd(8u, 0x000001AAu, 1u);
    if (st == OL_OK) {
        bool volt_ok = false;
        st = ol_sd_decode_r7(SDMMC2->RESP1, 0xAAu, &volt_ok);
        if (st == OL_OK && volt_ok) {
            is_v2 = true;
        } else {
            return st;
        }
    } else if (st == OL_ERR_TIMEOUT) {
        /* Standard Capacity SDSC v1.x does not support CMD8 */
        is_v2 = false;
    } else {
        return st;
    }

    /* 9. ACMD41: Inquiry and voltage negotiation loop */
    uint32_t acmd41_arg = 0x00FF8000u; /* 2.7V - 3.6V range */
    if (is_v2) {
        acmd41_arg |= (1u << 30); /* HCS = 1 (Host Capacity Support) */
    }

    uint32_t start_ms = ol_bsp_millis();
    bool card_ready = false;
    uint32_t ocr = 0;

    while ((uint32_t)(ol_bsp_millis() - start_ms) < 1500u) {
        ol_bsp_watchdog_kick();
        st = sdmmc_send_app_cmd(0u, 41u, acmd41_arg, 1u);
        if (st == OL_OK) {
            ocr = SDMMC2->RESP1;
            if (ol_sd_ocr_is_ready(ocr)) {
                card_ready = true;
                break;
            }
        }
        ol_bsp_delay_ms(10);
    }

    if (!card_ready) {
        return OL_ERR_TIMEOUT;
    }

    /* Determine card type from OCR */
    if (is_v2) {
        if (ol_sd_ocr_is_ccs(ocr)) {
            s_card_info.card_type = OL_SD_CARD_TYPE_SDHC_SDXC;
        } else {
            s_card_info.card_type = OL_SD_CARD_TYPE_SDSC_V2;
        }
    } else {
        s_card_info.card_type = OL_SD_CARD_TYPE_SDSC_V1;
    }

    /* 10. CMD2: ALL_SEND_CID (get CID 128-bit, R2 long response) */
    st = sdmmc_send_cmd(2u, 0u, 3u);
    if (st != OL_OK) {
        return st;
    }
    uint32_t cid_words[4] = {
        SDMMC2->RESP1,
        SDMMC2->RESP2,
        SDMMC2->RESP3,
        SDMMC2->RESP4
    };
    st = ol_sd_parse_cid_words(cid_words, &s_card_info.cid);
    if (st != OL_OK) {
        return st;
    }

    /* 11. CMD3: SEND_RELATIVE_ADDR (get RCA, R6 response) */
    st = sdmmc_send_cmd(3u, 0u, 1u);
    if (st != OL_OK) {
        return st;
    }
    ol_status_t r6_status = OL_OK;
    st = ol_sd_decode_r6(SDMMC2->RESP1, &s_card_info.rca, &r6_status);
    if (st != OL_OK || r6_status != OL_OK) {
        return (st != OL_OK) ? st : r6_status;
    }

    /* 12. CMD9: SEND_CSD (get CSD 128-bit, R2 long response) */
    st = sdmmc_send_cmd(9u, (uint32_t)s_card_info.rca << 16, 3u);
    if (st != OL_OK) {
        return st;
    }
    uint32_t csd_words[4] = {
        SDMMC2->RESP1,
        SDMMC2->RESP2,
        SDMMC2->RESP3,
        SDMMC2->RESP4
    };
    st = ol_sd_parse_csd_words(csd_words, &s_card_info.csd);
    if (st != OL_OK) {
        return st;
    }
    s_card_info.sector_count = s_card_info.csd.sector_count;
    s_card_info.capacity_bytes = s_card_info.csd.capacity_bytes;

    /* 13. CMD7: SELECT_CARD (select card by RCA to enter TRAN state) */
    st = sdmmc_send_cmd(7u, (uint32_t)s_card_info.rca << 16, 1u);
    if (st != OL_OK) {
        return st;
    }
    st = ol_sd_decode_r1(SDMMC2->RESP1);
    if (st != OL_OK) {
        return st;
    }

    /* 14. ACMD6: SET_BUS_WIDTH to 4-bit bus (arg = 0x2) */
    st = sdmmc_send_app_cmd(s_card_info.rca, 6u, 0x02u, 1u);
    if (st != OL_OK) {
        return st;
    }
    st = ol_sd_decode_r1(SDMMC2->RESP1);
    if (st != OL_OK) {
        return st;
    }

    /* 15. Switch SDMMC2 clock to 24 MHz with 4-bit wide bus:
     *     CLKDIV = 0 -> 48 MHz / (0 + 2) = 24 MHz.
     *     WIDBUS = 01b (SDMMC_CLKCR_WIDBUS_0) -> 4-bit bus. */
    SDMMC2->CLKCR = (0x00u << SDMMC_CLKCR_CLKDIV_Pos) |
                    SDMMC_CLKCR_WIDBUS_0 |
                    SDMMC_CLKCR_CLKEN;

    /* 16. CMD16: SET_BLOCKLEN to 512 bytes for SDSC cards (SDHC has fixed 512) */
    if (s_card_info.card_type != OL_SD_CARD_TYPE_SDHC_SDXC) {
        st = sdmmc_send_cmd(16u, 512u, 1u);
        if (st != OL_OK) {
            return st;
        }
        st = ol_sd_decode_r1(SDMMC2->RESP1);
        if (st != OL_OK) {
            return st;
        }
    }

    s_card_info.initialized = true;
    return OL_OK;
}

void ol_sdmmc_deinit(void)
{
    /* Power off and disable clocks */
    SDMMC2->POWER = 0;
    SDMMC2->CLKCR = 0;
    RCC->APB2ENR &= ~RCC_APB2ENR_SDMMC2EN;
    s_card_info.initialized = false;
}

bool ol_sdmmc_is_ready(void)
{
    return s_card_info.initialized;
}

const ol_sd_card_info_t *ol_sdmmc_get_card_info(void)
{
    return &s_card_info;
}

ol_status_t ol_sdmmc_read_blocks(uint32_t sector, uint32_t count, uint8_t *dest)
{
    if (!s_card_info.initialized) {
        return OL_ERR_STATE;
    }
    if (dest == NULL || count == 0) {
        return OL_ERR_ARG;
    }

    /* SDHC/SDXC uses block addressing (sector number).
     * SDSC uses byte addressing (sector * 512). */
    uint32_t addr = sector;
    if (s_card_info.card_type != OL_SD_CARD_TYPE_SDHC_SDXC) {
        addr = sector * 512u;
    }

    uint32_t total_bytes = count * 512u;
    uint32_t words_left = total_bytes / 4u;

    /* 1. Clear status and data control registers */
    SDMMC2->ICR = 0xFFFFFFFFu;

    /* 2. Configure Data Timer: 24 MHz clock, 100 ms timeout = 2,400,000 cycles */
    SDMMC2->DTIMER = 2400000u;

    /* 3. Configure Data Length */
    SDMMC2->DLEN = total_bytes;

    /* 4. Configure Data Control:
     *    Direction: Card to controller (SDMMC_DCTRL_DTDIR = 2)
     *    Mode: Block transfer (DTMODE = 0)
     *    Block size: 512 bytes = 2^9 (DBLOCKSIZE = 9)
     *    Enable: DTEN = 1 */
    SDMMC2->DCTRL = (9u << SDMMC_DCTRL_DBLOCKSIZE_Pos) |
                    SDMMC_DCTRL_DTDIR |
                    SDMMC_DCTRL_DTEN;

    /* 5. Send read command: CMD17 (single) or CMD18 (multiple) */
    uint32_t cmd = (count == 1u) ? 17u : 18u;
    ol_status_t st = sdmmc_send_cmd(cmd, addr, 1u);
    if (st != OL_OK) {
        SDMMC2->DCTRL = 0;
        return st;
    }
    st = ol_sd_decode_r1(SDMMC2->RESP1);
    if (st != OL_OK) {
        SDMMC2->DCTRL = 0;
        return st;
    }

    /* 6. Polling FIFO read loop */
    uint8_t *ptr = dest;
    uint32_t start_ms = ol_bsp_millis();
    ol_status_t status = OL_OK;

    while (words_left > 0) {
        uint32_t sta = SDMMC2->STA;

        if (sta & SDMMC_STA_RXOVERR) {
            SDMMC2->ICR = SDMMC_ICR_RXOVERRC;
            status = OL_ERR_OVERRUN;
            break;
        }
        if (sta & SDMMC_STA_DCRCFAIL) {
            SDMMC2->ICR = SDMMC_ICR_DCRCFAILC;
            status = OL_ERR_CRC;
            break;
        }
        if (sta & SDMMC_STA_DTIMEOUT) {
            SDMMC2->ICR = SDMMC_ICR_DTIMEOUTC;
            status = OL_ERR_TIMEOUT;
            break;
        }

        /* Burst read 8 words (32 bytes) when FIFO is half full */
        if ((sta & SDMMC_STA_RXFIFOHF) && (words_left >= 8u)) {
            for (int i = 0; i < 8; i++) {
                uint32_t w = SDMMC2->FIFO;
                memcpy(ptr, &w, 4);
                ptr += 4;
            }
            words_left -= 8u;
            continue;
        }

        /* Single word read when data is available */
        if (sta & SDMMC_STA_RXDAVL) {
            uint32_t w = SDMMC2->FIFO;
            memcpy(ptr, &w, 4);
            ptr += 4;
            words_left--;
            continue;
        }

        if ((uint32_t)(ol_bsp_millis() - start_ms) > 2000u) {
            status = OL_ERR_TIMEOUT;
            break;
        }
        ol_bsp_watchdog_kick();
    }

    /* 7. Wait for transfer completion */
    if (status == OL_OK) {
        while (!(SDMMC2->STA & (SDMMC_STA_DATAEND | SDMMC_STA_DCRCFAIL | SDMMC_STA_DTIMEOUT))) {
            if ((uint32_t)(ol_bsp_millis() - start_ms) > 2500u) {
                status = OL_ERR_TIMEOUT;
                break;
            }
            ol_bsp_watchdog_kick();
        }
        if (SDMMC2->STA & SDMMC_STA_DCRCFAIL) {
            SDMMC2->ICR = SDMMC_ICR_DCRCFAILC;
            status = OL_ERR_CRC;
        }
        SDMMC2->ICR = SDMMC_ICR_DATAENDC | SDMMC_ICR_DBCKENDC;
    }

    /* 8. If multiple block read, issue CMD12 (STOP_TRANSMISSION) */
    if (count > 1u) {
        ol_status_t stop_st = sdmmc_send_cmd(12u, 0u, 1u);
        if (status == OL_OK && stop_st != OL_OK) {
            status = stop_st;
        }
    }

    /* Disable data path */
    SDMMC2->DCTRL = 0;
    return status;
}
