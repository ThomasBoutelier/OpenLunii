/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * BSP minimal STM32F7 pour le bring-up : horloge HSI, SysTick, UART en
 * scrutation, GPIO, chien de garde. Accès registres via CMSIS uniquement
 * (pas de HAL à ce stade : docs/decisions/0003-bring-up-sans-rtos.md).
 */
#ifndef OL_BSP_H
#define OL_BSP_H

#include <stdbool.h>
#include <stdint.h>

#include "stm32f7xx.h"

/* Horloge système fixée à HSI 16 MHz : seule source connue avec certitude
 * (la fréquence du quartz HSE des Lunii n'est pas documentée). */
#define OL_BSP_SYSCLK_HZ 16000000u

void ol_bsp_clock_use_hsi(void);
void ol_bsp_systick_init(void);
uint32_t ol_bsp_millis(void);
void ol_bsp_delay_ms(uint32_t ms);

/* Rafraîchit l'IWDG (sans effet s'il n'est pas démarré). */
void ol_bsp_watchdog_kick(void);

/* ---- GPIO ---- */
typedef enum { OL_PULL_NONE = 0, OL_PULL_UP = 1, OL_PULL_DOWN = 2 } ol_pull_t;
void ol_gpio_enable_port(GPIO_TypeDef *port);
void ol_gpio_input(GPIO_TypeDef *port, unsigned pin, ol_pull_t pull);
void ol_gpio_output(GPIO_TypeDef *port, unsigned pin, bool initial_level);
void ol_gpio_write(GPIO_TypeDef *port, unsigned pin, bool level);
void ol_gpio_analog(GPIO_TypeDef *port, unsigned pin);
void ol_gpio_af(GPIO_TypeDef *port, unsigned pin, unsigned af);

/* ---- UART (scrutation) ---- */
void ol_uart_init(USART_TypeDef *uart, uint32_t pclk_hz, uint32_t baud);
void ol_uart_putc(USART_TypeDef *uart, char c);
void ol_uart_puts(USART_TypeDef *uart, const char *s);
int ol_uart_getc(USART_TypeDef *uart); /* -1 si aucun caractère */

#endif
