/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_clock.c
 * @brief STM32F730 clock driver implementation.
 */
#include "ol_clock.h"

#include "bsp.h"

/** Maximum iterations for ready-flag busy wait loops before timing out. */
#define OL_CLOCK_TIMEOUT_CYCLES 200000u

ol_status_t ol_clock_pll_96mhz_from_hsi(void)
{
    uint32_t timeout;

    /* 1. Ensure HSI is enabled and ready. */
    RCC->CR |= RCC_CR_HSION;
    timeout = OL_CLOCK_TIMEOUT_CYCLES;
    while (!(RCC->CR & RCC_CR_HSIRDY)) {
        if (--timeout == 0) {
            return OL_ERR_TIMEOUT;
        }
    }

    /* 2. Configure FLASH latency to 3 wait states BEFORE raising SYSCLK.
     * Narrow exception: only LATENCY field in FLASH->ACR is modified.
     * At 96 MHz (voltage range 2.7 - 3.6 V), RM0431 specifies 3 wait states. */
    uint32_t acr = FLASH->ACR;
    acr &= ~FLASH_ACR_LATENCY;
    acr |= FLASH_ACR_LATENCY_3WS;
    FLASH->ACR = acr;

    timeout = OL_CLOCK_TIMEOUT_CYCLES;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_3WS) {
        if (--timeout == 0) {
            return OL_ERR_TIMEOUT;
        }
    }

    /* 3. Disable main PLL before configuring its parameters. */
    RCC->CR &= ~RCC_CR_PLLON;
    timeout = OL_CLOCK_TIMEOUT_CYCLES;
    while (RCC->CR & RCC_CR_PLLRDY) {
        if (--timeout == 0) {
            /* Restore 0 wait states before failing */
            FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_0WS;
            return OL_ERR_TIMEOUT;
        }
    }

    /* 4. Configure PLL:
     *    Source = HSI 16 MHz (PLLSRC = 0)
     *    M = 16  -> VCO input  = 16 MHz / 16 = 1 MHz (allowed: 1..2 MHz)
     *    N = 192 -> VCO output = 1 MHz * 192 = 192 MHz (allowed: 100..432 MHz)
     *    P = 2   -> PLLCLK     = 192 MHz / 2 = 96 MHz (00b in PLLP field)
     *    Q = 4   -> PLL48CLK   = 192 MHz / 4 = 48 MHz */
    RCC->PLLCFGR = (16u << RCC_PLLCFGR_PLLM_Pos) |
                   (192u << RCC_PLLCFGR_PLLN_Pos) |
                   (0u << RCC_PLLCFGR_PLLP_Pos) |
                   (4u << RCC_PLLCFGR_PLLQ_Pos) |
                   RCC_PLLCFGR_PLLSRC_HSI;

    /* 5. Enable PLL and wait for lock. */
    RCC->CR |= RCC_CR_PLLON;
    timeout = OL_CLOCK_TIMEOUT_CYCLES;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {
        if (--timeout == 0) {
            /* Restore 0 wait states before failing */
            FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_0WS;
            return OL_ERR_TIMEOUT;
        }
    }

    /* 6. Configure bus prescalers:
     *    HCLK  = SYSCLK / 1 = 96 MHz
     *    PCLK1 = HCLK / 2   = 48 MHz (max APB1 is 54 MHz; timers run at 2*48 = 96 MHz)
     *    PCLK2 = HCLK / 2   = 48 MHz (matches official Lunii DOC-D; timers run at 96 MHz) */
    uint32_t cfgr = RCC->CFGR;
    cfgr &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2);
    cfgr |= RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_PPRE2_DIV2;
    RCC->CFGR = cfgr;

    /* 7. Switch system clock to PLL. */
    cfgr = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    RCC->CFGR = cfgr;

    timeout = OL_CLOCK_TIMEOUT_CYCLES;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
        if (--timeout == 0) {
            /* Switch back to HSI and abort */
            ol_clock_use_hsi();
            return OL_ERR_TIMEOUT;
        }
    }

    /* 8. Update CMSIS core clock and SysTick. */
    SystemCoreClock = OL_CLOCK_PLL_SYSCLK_HZ;
    SysTick_Config(SystemCoreClock / 1000u);

    return OL_OK;
}

void ol_clock_use_hsi(void)
{
    uint32_t timeout;

    /* 1. Ensure HSI is on. */
    RCC->CR |= RCC_CR_HSION;
    timeout = OL_CLOCK_TIMEOUT_CYCLES;
    while (!(RCC->CR & RCC_CR_HSIRDY)) {
        if (--timeout == 0) {
            break;
        }
    }

    /* 2. Switch SYSCLK to HSI. */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
    timeout = OL_CLOCK_TIMEOUT_CYCLES;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {
        if (--timeout == 0) {
            break;
        }
    }

    /* 3. Reset APB prescalers to /1. */
    RCC->CFGR &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2);

    /* 4. Disable PLL. */
    RCC->CR &= ~RCC_CR_PLLON;

    /* 5. Lower FLASH latency to 0 wait states AFTER returning to 16 MHz. */
    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_0WS;

    /* 6. Update CMSIS core clock and SysTick. */
    SystemCoreClock = OL_BSP_SYSCLK_HZ;
    SysTick_Config(SystemCoreClock / 1000u);
}

bool ol_clock_is_pll_active(void)
{
    return (RCC->CFGR & RCC_CFGR_SWS) == RCC_CFGR_SWS_PLL;
}

uint32_t ol_clock_get_sysclk(void)
{
    return ol_clock_is_pll_active() ? OL_CLOCK_PLL_SYSCLK_HZ : OL_BSP_SYSCLK_HZ;
}

uint32_t ol_clock_get_pclk1(void)
{
    return ol_clock_is_pll_active() ? OL_CLOCK_PLL_PCLK1_HZ : OL_BSP_SYSCLK_HZ;
}

uint32_t ol_clock_get_pclk2(void)
{
    return ol_clock_is_pll_active() ? OL_CLOCK_PLL_PCLK2_HZ : OL_BSP_SYSCLK_HZ;
}

uint32_t ol_clock_get_timclk1(void)
{
    /* On STM32F7: when APB1 prescaler is /2, timer clock is 2 * PCLK1 = SYSCLK (96 MHz).
     * On HSI (APB1 prescaler /1), timer clock is PCLK1 = 16 MHz. */
    return ol_clock_is_pll_active() ? (2u * OL_CLOCK_PLL_PCLK1_HZ) : OL_BSP_SYSCLK_HZ;
}

uint32_t ol_clock_get_timclk2(void)
{
    /* When APB2 prescaler is /2, timer clock is 2 * PCLK2 = SYSCLK (96 MHz). */
    return ol_clock_is_pll_active() ? (2u * OL_CLOCK_PLL_PCLK2_HZ) : OL_BSP_SYSCLK_HZ;
}
