/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_clock.h
 * @brief STM32F730 clock driver: optional 96 MHz PLL from internal HSI oscillator.
 *
 * Configures the system clock to 96 MHz using the internal 16 MHz HSI oscillator
 * as PLL source:
 *   VCO input  = HSI (16 MHz) / PLLM (16) = 1 MHz
 *   VCO output = 1 MHz * PLLN (192)       = 192 MHz
 *   SYSCLK     = 192 MHz / PLLP (2)       = 96 MHz
 *   PLL48CLK   = 192 MHz / PLLQ (4)       = 48 MHz (for USB / SDMMC)
 *
 * Bus prescalers:
 *   AHB  = SYSCLK / 1 = 96 MHz
 *   APB1 = HCLK / 2   = 48 MHz (max allowed on APB1 is 54 MHz; TIM2..7 run at 96 MHz)
 *   APB2 = HCLK / 2   = 48 MHz (matches official Lunii firmware DOC-D; TIM1/8 run at 96 MHz)
 *
 * Flash wait states:
 *   FLASH->ACR LATENCY is configured to 3 wait states BEFORE raising SYSCLK,
 *   and restored to 0 wait states AFTER returning to HSI (16 MHz).
 *   Only the LATENCY field of FLASH->ACR is accessed; all other FLASH registers
 *   remain forbidden.
 *
 * Timeouts:
 *   Every wait for ready flags (HSIRDY, PLLRDY, SWS) has a bounded loop timeout.
 *   On failure, the driver cleans up and falls back to HSI, returning OL_ERR_TIMEOUT.
 */
#ifndef OL_CLOCK_H
#define OL_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ol_common.h"

/** Target PLL system clock frequency in Hz. */
#define OL_CLOCK_PLL_SYSCLK_HZ 96000000u

/** Target APB1 bus clock frequency in Hz (SYSCLK / 2). */
#define OL_CLOCK_PLL_PCLK1_HZ 48000000u

/** Target APB2 bus clock frequency in Hz (SYSCLK / 2). */
#define OL_CLOCK_PLL_PCLK2_HZ 48000000u

/** Target PLL48 clock frequency in Hz. */
#define OL_CLOCK_PLL_48CLK_HZ 48000000u

/**
 * @brief Switch SYSCLK to 96 MHz via PLL driven by HSI 16 MHz.
 *
 * Steps FLASH->ACR latency to 3 wait states before switching, waits for PLL lock,
 * and updates SystemCoreClock and SysTick timer.
 *
 * @return OL_OK on success, or OL_ERR_TIMEOUT on failure (in which case the system
 *         remains safely on HSI 16 MHz with 0 wait states).
 */
ol_status_t ol_clock_pll_96mhz_from_hsi(void);

/**
 * @brief Switch SYSCLK back to HSI 16 MHz and shut down the PLL.
 *
 * Restores APB prescalers to /1, turns off PLL, lowers FLASH latency to 0 wait states,
 * and updates SystemCoreClock and SysTick timer.
 */
void ol_clock_use_hsi(void);

/**
 * @brief Check whether the PLL is currently active as SYSCLK source.
 *
 * @return true if SYSCLK is sourced from PLL, false if HSI.
 */
bool ol_clock_is_pll_active(void);

/**
 * @brief Return current SYSCLK frequency in Hz.
 */
uint32_t ol_clock_get_sysclk(void);

/**
 * @brief Return current APB1 peripheral clock frequency in Hz.
 */
uint32_t ol_clock_get_pclk1(void);

/**
 * @brief Return current APB2 peripheral clock frequency in Hz.
 */
uint32_t ol_clock_get_pclk2(void);

/**
 * @brief Return current APB1 timer clock frequency in Hz (TIM2..7, TIM12..14).
 *
 * On STM32F7, when APBx prescaler is > 1, timer clock is 2 * PCLKx.
 */
uint32_t ol_clock_get_timclk1(void);

/**
 * @brief Return current APB2 timer clock frequency in Hz (TIM1, TIM8..11).
 */
uint32_t ol_clock_get_timclk2(void);

#endif /* OL_CLOCK_H */
