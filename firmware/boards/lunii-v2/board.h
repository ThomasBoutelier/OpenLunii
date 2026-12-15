/*
 * Lunii V2 (« Ma Fabrique à Histoires », PCB marqué 4MV02) — définitions
 * de carte.
 *
 * Chaque définition porte son statut (voir docs/hardware/gpio-matrix.md) :
 *   [DOC]   confirmé par une source documentaire
 *   [EXP]   confirmé expérimentalement sur notre matériel
 *   [HYP]   hypothèse (ex. déduit de la V3)
 * Rien ici n'est encore [EXP].
 */
#ifndef OL_BOARD_LUNII_V2_H
#define OL_BOARD_LUNII_V2_H

#include "bsp.h"

/* Console de débogage : UART4, PA0 = TX, PA1 = RX, AF8.
 * [DOC] pour la V3 (Lunii_v3.RE HARDWARE_v3.md, photo UART_MCU.png) et
 * l'existence d'UART4 en V2 (ANALYSIS_v2.md : « UART4 » initialisé par le
 * bootloader) ; [HYP] pour les broches en V2. AF8 [DOC] (datasheet
 * STM32F730, table 12). */
#define OL_BOARD_CONSOLE_UART UART4
#define OL_BOARD_CONSOLE_PORT GPIOA
#define OL_BOARD_CONSOLE_TX_PIN 0u
#define OL_BOARD_CONSOLE_RX_PIN 1u
#define OL_BOARD_CONSOLE_AF 8u
#define OL_BOARD_CONSOLE_CLK_EN() (RCC->APB1ENR |= RCC_APB1ENR_UART4EN)
#define OL_BOARD_CONSOLE_BAUD 115200u /* [HYP] débit de la console d'origine inconnu */

/* Entrées connues en V3 (TM_dump_state), supposées identiques en V2 [HYP]. */
typedef struct {
    const char *name;
    GPIO_TypeDef *port;
    uint8_t pin;
} ol_board_input_t;

#define OL_BOARD_V3_INPUTS                         \
    {                                              \
        {"HOME (V3)", GPIOA, 2},                   \
        {"PAUSE (V3)", GPIOC, 1},                  \
        {"OK (V3)", GPIOC, 13},                    \
        {"MOLETTE L (V3)", GPIOD, 10},             \
        {"MOLETTE U (V3)", GPIOD, 11},             \
        {"MOLETTE R (V3)", GPIOD, 12},             \
        {"MOLETTE D (V3)", GPIOD, 13},             \
        {"USB (V3)", GPIOB, 13},                   \
        {"HW_VER0 (V3)", GPIOD, 0},                \
        {"HW_VER1 (V3)", GPIOD, 1},                \
    }

/* Broches JAMAIS reconfigurées par le bring-up :
 *  - PA13/PA14 : SWDIO/SWCLK (lien de débogage) ;
 *  - PA15, PB3, PB4 : JTAG (JTDI, JTDO/SWO, NJTRST) ;
 *  - PA0/PA1 : console ;
 *  - PC14/PC15 : quartz LSE éventuel ; PH0/PH1 : quartz HSE éventuel. */
#define OL_BOARD_PROTECTED_A ((1u << 0) | (1u << 1) | (1u << 13) | (1u << 14) | (1u << 15))
#define OL_BOARD_PROTECTED_B ((1u << 3) | (1u << 4))
#define OL_BOARD_PROTECTED_C ((1u << 14) | (1u << 15))

#endif
