/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Lunii V2 (« Ma Fabrique à Histoires », PCB marqué 4MV02) — définitions
 * de carte.
 *
 * Chaque définition porte son statut (voir docs/hardware/gpio-matrix.md) :
 *   [DOC]   confirmé par une source documentaire
 *   [DOC-D] lu dans la décompilation du firmware officiel
 *   [EXP]   confirmé expérimentalement sur notre matériel
 *   [HYP]   hypothèse (ex. déduit de la V3)
 * Rien ici n'est encore [EXP].
 */
#ifndef OL_BOARD_LUNII_V2_H
#define OL_BOARD_LUNII_V2_H

#include "bsp.h"

/* Statut [DOC-D] : lu dans la décompilation du firmware officiel v2.22
 * (docs/hardware/lunii-v2/hardware.md, adresses citées) — configuration
 * logicielle certaine, raccordement électrique à confirmer [EXP]. */

/* Console : UART4, PA0 = TX, PA1 = RX, AF8, 115200 8N1 [DOC-D]. */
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

/* Entrées [DOC-D]. Boutons et molette actifs bas, sans tirage interne. */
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
        {"JACK (1=inséré)", GPIOA, 7},             \
        {"USB (0=branché)", GPIOA, 10},            \
        {"HW_VER0", GPIOD, 0},                     \
        {"HW_VER1", GPIOD, 1},                     \
        {"HW_VER2", GPIOD, 2},                     \
        {"HW_VER3", GPIOD, 3},                     \
    }

/* Sorties connues [DOC-D] — NON pilotées par le bring-up :
 *  PC4 = ampli activé (1), PC5 = ampli en sourdine (1), PB0 = HP(0)/casque(1),
 *  PF2 = pont de mesure batterie, PE9 = rétroéclairage (TIM1_CH1),
 *  PE11/PE13/PE15 = écran D/C, RESET, CS ; PE12/PE14 = SPI4 SCK/MOSI. */

/* Broches JAMAIS reconfigurées par le bring-up :
 *  - PA13/PA14 : SWDIO/SWCLK (lien de débogage) ;
 *  - PA15, PB3, PB4 : JTAG (JTDI, JTDO/SWO, NJTRST) ;
 *  - PA0/PA1 : console ;
 *  - PC14/PC15 : quartz LSE éventuel ; PH0/PH1 : quartz HSE éventuel. */
#define OL_BOARD_PROTECTED_A ((1u << 0) | (1u << 1) | (1u << 13) | (1u << 14) | (1u << 15))
#define OL_BOARD_PROTECTED_B ((1u << 3) | (1u << 4))
#define OL_BOARD_PROTECTED_C ((1u << 14) | (1u << 15))

#endif
