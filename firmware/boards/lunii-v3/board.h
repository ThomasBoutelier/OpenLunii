/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Lunii V3 (PCB « V3.0 H0-EALUN-KMD02 ») — définitions de carte communes
 * à toutes les révisions connues. Ce qui varie selon la révision est dans
 * ol_v3_profile.h.
 *
 * Chaque définition porte son statut (voir docs/hardware/gpio-matrix.md) :
 *   [DOC]   confirmé par une source documentaire
 *   [DOC-D] lu dans la décompilation du firmware officiel
 *   [EXP]   confirmé expérimentalement sur notre matériel
 *   [HYP]   hypothèse
 * Rien ici n'est encore [EXP].
 */
#ifndef OL_BOARD_LUNII_V3_H
#define OL_BOARD_LUNII_V3_H

#include <stdbool.h>
#include <stddef.h>

#include "bsp.h"
#include "core/ol_common.h"
#include "ol_v3_profile.h"

/* Statut [DOC-D] : lu dans la décompilation du firmware officiel 3.1.2
 * (docs/hardware/lunii-v3/hardware.md, docs/hardware/gpio-matrix.md) — configuration
 * logicielle certaine, raccordement électrique à confirmer [EXP]. */

/* Console : UART4, PA0 = TX, PA1 = RX, AF8, 115200 8N1 [DOC-D, DOC photo]. */
#define OL_BOARD_CONSOLE_UART UART4
#define OL_BOARD_CONSOLE_PORT GPIOA
#define OL_BOARD_CONSOLE_TX_PIN 0u
#define OL_BOARD_CONSOLE_RX_PIN 1u
#define OL_BOARD_CONSOLE_AF 8u
#define OL_BOARD_CONSOLE_CLK_EN() (RCC->APB1ENR |= RCC_APB1ENR_UART4EN)
#define OL_BOARD_CONSOLE_BAUD 115200u

/* Quartz HSE : 25 MHz [DOC-D] (PLLM = 25 dans le firmware officiel). Le
 * bring-up reste sur HSI 16 MHz tant que le quartz n'est pas confirmé. */
#define OL_BOARD_HSE_HZ 25000000u

/* Inputs [DOC-D, V3 firmware 3.1.2]. Buttons and wheel active low, no
 * internal pull. Read passively by the bring-up explorer. Board revision
 * differences (amplifier, charger) live in ol_v3_profile.h, not here. */
typedef struct {
    const char *name;
    GPIO_TypeDef *port;
    uint8_t pin;
} ol_board_input_t;

#define OL_BOARD_INPUTS                            \
    {                                              \
        {"MAISON (0=appui)", GPIOA, 2},            \
        {"PAUSE (0=appui)", GPIOC, 1},             \
        {"OK (0=appui)", GPIOC, 13},               \
        {"MOLETTE PD10", GPIOD, 10},               \
        {"MOLETTE PD11", GPIOD, 11},               \
        {"MOLETTE PD12", GPIOD, 12},               \
        {"MOLETTE PD13", GPIOD, 13},               \
        {"JACK PA7 (ADC)", GPIOA, 7},              \
        {"JACK PA6 (ADC)", GPIOA, 6},              \
        {"USB (1=branché)", GPIOB, 13},            \
        {"REV PD0", GPIOD, 0},                     \
        {"REV PD1", GPIOD, 1},                     \
        {"AMPLI PD3 (1=MAX9792)", GPIOD, 3},       \
        {"CHARGEUR PD4 (1=BQ25170)", GPIOD, 4},    \
    }

/* Known outputs [DOC-D] - NOT driven by the bring-up:
 *  PAM8019 boards: PC4 = amp enable, PC5 = mute, PB0 = speaker/headphones;
 *  MAX9792 boards: PB0/PB1; PE9 = backlight (TIM1_CH1);
 *  PE11/PE13/PE15 = screen D/C, RESET, CS; PE12/PE14 = SPI4 SCK/MOSI. */

/* Broches JAMAIS reconfigurées par le bring-up :
 *  - PA13/PA14 : SWDIO/SWCLK (lien de débogage) ;
 *  - PA15, PB3, PB4 : JTAG (JTDI, JTDO/SWO, NJTRST) ;
 *  - PA0/PA1 : console ;
 *  - PC14/PC15 : quartz LSE éventuel ; PH0/PH1 : quartz HSE éventuel ;
 *  - PC8..PC12, PD2 : SDMMC1 vers l'ESP32 (V3) ;
 *  - PB2, PB6, PE2, PF6, PF8, PF9 : QUADSPI (firmware d'origine). */
#define OL_BOARD_PROTECTED_A ((1u << 0) | (1u << 1) | (1u << 13) | (1u << 14) | (1u << 15))
#define OL_BOARD_PROTECTED_B ((1u << 2) | (1u << 3) | (1u << 4) | (1u << 6))
#define OL_BOARD_PROTECTED_C \
    ((1u << 8) | (1u << 9) | (1u << 10) | (1u << 11) | (1u << 12) | (1u << 14) | (1u << 15))
#define OL_BOARD_PROTECTED_D (1u << 2)
#define OL_BOARD_PROTECTED_E (1u << 2)
#define OL_BOARD_PROTECTED_F ((1u << 6) | (1u << 8) | (1u << 9))

/* Hardware profile of the running board (board_profile.c). */
typedef struct {
    ol_v3_straps_t straps;
    bool stable; /* same strap levels with internal pull-up and pull-down */
    unsigned revision;
    const ol_v3_profile_t *selected;  /* explicit build-time choice */
    const ol_v3_profile_t *suggested; /* what the straps point to */
    const ol_v3_profile_t *detected;  /* NULL while detection is not validated */
} ol_board_profile_t;

/* Reads the straps (inputs only, pulls restored to none) and checks the
 * explicit profile: OL_OK only when a profile is selected and the straps
 * are stable (same level with pull-up and pull-down) and agree. */
int ol_board_profile_resolve(ol_board_profile_t *out);
void ol_board_profile_describe(const ol_board_profile_t *p, char *buf, size_t len);

#endif
