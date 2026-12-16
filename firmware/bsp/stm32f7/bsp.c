/* SPDX-License-Identifier: GPL-3.0-only */
#include "bsp.h"

uint32_t SystemCoreClock = OL_BSP_SYSCLK_HZ;
static volatile uint32_t s_millis;

extern uint32_t __vector_table[];

/* Appelée par le code de démarrage CMSIS avant l'initialisation de .data/.bss. */
void SystemInit(void)
{
    /* FPU : accès complet CP10/CP11 (le code est compilé en hard-float). */
    SCB->CPACR |= (3UL << 20) | (3UL << 22);
    __DSB();
    __ISB();
    /* Table des vecteurs : celle de cette image (RAM ou QSPI). */
    SCB->VTOR = (uint32_t)__vector_table;
}

void ol_bsp_clock_use_hsi(void)
{
    /* Après un reset, le cœur est déjà sur HSI : ceci ne change rien. Si un
     * bootloader a configuré une PLL, on revient sur HSI sans couper la PLL
     * (la QSPI éventuellement utilisée en XIP reste cadencée par AHB). */
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) {
    }
    RCC->CFGR &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 | RCC_CFGR_SW);
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {
    }
    SystemCoreClock = OL_BSP_SYSCLK_HZ;
}

void SysTick_Handler(void) { s_millis++; }

void ol_bsp_systick_init(void) { SysTick_Config(SystemCoreClock / 1000u); }

uint32_t ol_bsp_millis(void) { return s_millis; }

void ol_bsp_delay_ms(uint32_t ms)
{
    uint32_t start = s_millis;
    while ((uint32_t)(s_millis - start) < ms) {
        ol_bsp_watchdog_kick();
    }
}

void ol_bsp_watchdog_kick(void)
{
    /* La clé de rechargement est sans effet si l'IWDG n'est pas démarré. */
    IWDG->KR = 0xAAAAu;
}

/* ---- GPIO ---- */

void ol_gpio_enable_port(GPIO_TypeDef *port)
{
    unsigned idx = ((uint32_t)port - GPIOA_BASE) / (GPIOB_BASE - GPIOA_BASE);
    RCC->AHB1ENR |= (1UL << idx);
    (void)RCC->AHB1ENR; /* délai d'activation */
}

void ol_gpio_input(GPIO_TypeDef *port, unsigned pin, ol_pull_t pull)
{
    port->PUPDR = (port->PUPDR & ~(3UL << (2 * pin))) | ((uint32_t)pull << (2 * pin));
    port->MODER &= ~(3UL << (2 * pin)); /* 00 = entrée */
}

void ol_gpio_output(GPIO_TypeDef *port, unsigned pin, bool initial_level)
{
    ol_gpio_enable_port(port);
    if (initial_level) {
        port->BSRR = (1UL << pin);
    } else {
        port->BSRR = (1UL << (pin + 16u));
    }
    port->OTYPER &= ~(1UL << pin);                                                 /* push-pull */
    port->OSPEEDR = (port->OSPEEDR & ~(3UL << (2u * pin))) | (2UL << (2u * pin)); /* fast speed */
    port->PUPDR &= ~(3UL << (2u * pin));                                            /* no pull */
    port->MODER = (port->MODER & ~(3UL << (2u * pin))) | (1UL << (2u * pin));       /* 01 = output */
}

void ol_gpio_write(GPIO_TypeDef *port, unsigned pin, bool level)
{
    if (level) {
        port->BSRR = (1UL << pin);
    } else {
        port->BSRR = (1UL << (pin + 16u));
    }
}

void ol_gpio_analog(GPIO_TypeDef *port, unsigned pin)
{
    ol_gpio_enable_port(port);
    port->PUPDR &= ~(3UL << (2u * pin));                                            /* no pull */
    port->MODER |= (3UL << (2u * pin));                                             /* 11 = analog */
}

void ol_gpio_af(GPIO_TypeDef *port, unsigned pin, unsigned af)
{
    volatile uint32_t *afr = &port->AFR[pin / 8];
    unsigned shift = 4 * (pin % 8);
    *afr = (*afr & ~(0xFUL << shift)) | ((uint32_t)af << shift);
    port->OSPEEDR = (port->OSPEEDR & ~(3UL << (2 * pin))) | (1UL << (2 * pin)); /* vitesse moyenne */
    port->MODER = (port->MODER & ~(3UL << (2 * pin))) | (2UL << (2 * pin));    /* 10 = AF */
}

/* ---- UART ---- */

void ol_uart_init(USART_TypeDef *uart, uint32_t pclk_hz, uint32_t baud)
{
    uart->CR1 = 0;
    uart->BRR = (pclk_hz + baud / 2u) / baud; /* suréchantillonnage x16 */
    uart->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

void ol_uart_putc(USART_TypeDef *uart, char c)
{
    while (!(uart->ISR & USART_ISR_TXE)) {
    }
    uart->TDR = (uint8_t)c;
}

void ol_uart_puts(USART_TypeDef *uart, const char *s)
{
    while (*s) {
        if (*s == '\n') ol_uart_putc(uart, '\r');
        ol_uart_putc(uart, *s++);
    }
}

int ol_uart_getc(USART_TypeDef *uart)
{
    if (uart->ISR & USART_ISR_ORE) uart->ICR = USART_ICR_ORECF;
    if (!(uart->ISR & USART_ISR_RXNE)) return -1;
    return (int)(uart->RDR & 0xFFu);
}
