/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * OpenLunii — firmware de bring-up pour Lunii V3.
 *
 * Objectif : premier code personnel exécuté sur la Lunii, SANS rien écrire
 * en flash (chargé en RAM par SWD, voir docs/development/first-hardware-steps.md).
 *
 * Fonctions :
 *  1. bannière et identification sur la console UART4 (PA0 TX, 115200 8N1) ;
 *  2. lecture (seule) des registres d'option : niveau RDP, mode de l'IWDG ;
 *  3. explorateur GPIO PASSIF : toutes les broches non protégées des ports
 *     A à G passent en entrée SANS résistance de tirage, et chaque changement
 *     de niveau est journalisé -> appuyer sur chaque bouton / tourner la
 *     molette permet de construire la carte des entrées expérimentalement.
 *
 * Sécurité électrique : après `reset halt`, toutes les broches sont en mode
 * analogique (haute impédance). Le mode entrée numérique est également haute
 * impédance : ce programme ne pilote AUCUNE sortie. Les résistances de
 * tirage ne sont activées que sur demande explicite (touche 'u'/'d').
 *
 * Commandes console : 's' état complet, 'u'/'d'/'n' tirage haut/bas/aucun
 * sur toutes les broches explorées, 'v' entrées connues en V3, 'h' aide.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "input/ol_input.h"

#define CONSOLE OL_BOARD_CONSOLE_UART

static GPIO_TypeDef *const k_ports[] = {GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, GPIOF, GPIOG};
#define NPORTS (sizeof k_ports / sizeof k_ports[0])

static uint16_t s_explore_mask[NPORTS];
static uint16_t s_last[NPORTS];

static void con_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void con_printf(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    ol_uart_puts(CONSOLE, buf);
}

static void console_init(void)
{
    ol_gpio_enable_port(OL_BOARD_CONSOLE_PORT);
    OL_BOARD_CONSOLE_CLK_EN();
    (void)RCC->APB1ENR;
    ol_gpio_af(OL_BOARD_CONSOLE_PORT, OL_BOARD_CONSOLE_TX_PIN, OL_BOARD_CONSOLE_AF);
    ol_gpio_af(OL_BOARD_CONSOLE_PORT, OL_BOARD_CONSOLE_RX_PIN, OL_BOARD_CONSOLE_AF);
    /* APB1 = HCLK = SYSCLK (prédiviseurs remis à 1 par ol_bsp_clock_use_hsi). */
    ol_uart_init(CONSOLE, OL_BSP_SYSCLK_HZ, OL_BOARD_CONSOLE_BAUD);
}

static void print_identity(void)
{
    const uint32_t *uid = (const uint32_t *)UID_BASE;
    uint32_t idcode = DBGMCU->IDCODE;
    uint32_t optcr = FLASH->OPTCR;
    uint32_t rdp = (optcr >> 8) & 0xFFu;
    uint32_t csr = RCC->CSR;

    con_printf("\n\n=== OpenLunii bring-up V3 (exécution en RAM) ===\n");
    con_printf("compilé le " __DATE__ " " __TIME__ "\n");
    ol_board_profile_t prof;
    char line[200];
    (void)ol_board_profile_resolve(&prof);
    ol_board_profile_describe(&prof, line, sizeof line);
    con_printf("%s\n", line);
    con_printf("DBGMCU IDCODE : 0x%08lx (DEV_ID 0x%03lx, REV 0x%04lx ; F72x/F73x attendu : 0x452)\n",
         (unsigned long)idcode, (unsigned long)(idcode & 0xFFFu), (unsigned long)(idcode >> 16));
    con_printf("UID : %08lx %08lx %08lx\n", (unsigned long)uid[0], (unsigned long)uid[1],
         (unsigned long)uid[2]);
    con_printf("taille flash : %u Ko\n", (unsigned)*(const uint16_t *)FLASHSIZE_BASE);
    con_printf("FLASH_OPTCR : 0x%08lx -> RDP 0x%02lx (%s), IWDG %s\n", (unsigned long)optcr,
         (unsigned long)rdp,
         rdp == 0xAAu ? "niveau 0" : rdp == 0xCCu ? "NIVEAU 2" : "niveau 1",
         (optcr & FLASH_OPTCR_IWDG_SW) ? "logiciel" : "MATÉRIEL");
    con_printf("RCC_CSR (causes de reset) : 0x%08lx\n", (unsigned long)csr);
    con_printf("VTOR : 0x%08lx\n", (unsigned long)SCB->VTOR);
}

static uint16_t protected_mask(unsigned port_idx)
{
    switch (port_idx) {
    case 0: return OL_BOARD_PROTECTED_A;
    case 1: return OL_BOARD_PROTECTED_B;
    case 2: return OL_BOARD_PROTECTED_C;
    case 3: return OL_BOARD_PROTECTED_D;
    case 4: return OL_BOARD_PROTECTED_E;
    case 5: return OL_BOARD_PROTECTED_F;
    default: return 0;
    }
}

static void explorer_set_pull(ol_pull_t pull)
{
    for (unsigned p = 0; p < NPORTS; p++) {
        for (unsigned pin = 0; pin < 16; pin++) {
            if (s_explore_mask[p] & (1u << pin)) ol_gpio_input(k_ports[p], pin, pull);
        }
    }
}

static void explorer_init(void)
{
    for (unsigned p = 0; p < NPORTS; p++) {
        ol_gpio_enable_port(k_ports[p]);
        s_explore_mask[p] = (uint16_t)~protected_mask(p);
    }
    explorer_set_pull(OL_PULL_NONE);
    ol_bsp_delay_ms(5);
    for (unsigned p = 0; p < NPORTS; p++) {
        s_last[p] = (uint16_t)(k_ports[p]->IDR & s_explore_mask[p]);
    }
}

static void print_snapshot(void)
{
    con_printf("--- état des entrées (bit = niveau haut) ---\n");
    for (unsigned p = 0; p < NPORTS; p++) {
        uint16_t v = (uint16_t)(k_ports[p]->IDR & s_explore_mask[p]);
        con_printf("GPIO%c : 0x%04x  [", 'A' + p, v);
        for (int pin = 15; pin >= 0; pin--) {
            char c = (s_explore_mask[p] & (1u << pin)) ? ((v & (1u << pin)) ? '1' : '0') : '-';
            ol_uart_putc(CONSOLE, c);
        }
        con_printf("]\n");
    }
}

static void print_inputs(void)
{
    static const ol_board_input_t k_inputs[] = OL_BOARD_INPUTS;
    con_printf("--- entrées attendues (firmware officiel, à confirmer) ---\n");
    for (unsigned i = 0; i < sizeof k_inputs / sizeof k_inputs[0]; i++) {
        const ol_board_input_t *in = &k_inputs[i];
        con_printf("  %-16s P%c%-2u = %u\n", in->name, 'A' + (int)(((uint32_t)in->port - GPIOA_BASE) / 0x400u),
             in->pin, (unsigned)((in->port->IDR >> in->pin) & 1u));
    }
    con_printf("  code molette = %u (valeurs 0..9 attendues)\n",
               (unsigned)ol_wheel_code_from_gpiod(GPIOD->IDR));
}

/* Décodage de la molette (code absolu à 10 positions, firmware/app/input). */
static ol_wheel_t s_wheel;

static void wheel_poll(void)
{
    uint8_t code = ol_wheel_code_from_gpiod(GPIOD->IDR);
    int step = ol_wheel_update(&s_wheel, code);
    if (step) {
        con_printf("[%7lu ms] MOLETTE %s (position %u)\n", (unsigned long)ol_bsp_millis(),
                   step > 0 ? "+1" : "-1", (unsigned)s_wheel.pos);
    }
}

static void explorer_poll(void)
{
    uint32_t now = ol_bsp_millis();
    for (unsigned p = 0; p < NPORTS; p++) {
        uint16_t v = (uint16_t)(k_ports[p]->IDR & s_explore_mask[p]);
        uint16_t changed = v ^ s_last[p];
        if (!changed) continue;
        for (unsigned pin = 0; pin < 16; pin++) {
            if (changed & (1u << pin)) {
                con_printf("[%7lu ms] P%c%-2u %u -> %u\n", (unsigned long)now, 'A' + p, pin,
                     (unsigned)((s_last[p] >> pin) & 1u), (unsigned)((v >> pin) & 1u));
            }
        }
        s_last[p] = v;
    }
}

static void help(void)
{
    con_printf("commandes : s=état  v=entrées attendues  u/d/n=tirage haut/bas/aucun  h=aide\n");
    con_printf("Appuyez sur chaque bouton, tournez la molette et le potentiomètre,\n"
         "branchez/débranchez USB et casque : les changements s'affichent.\n");
}

int main(void)
{
    ol_bsp_clock_use_hsi();
    ol_bsp_systick_init();
    console_init();
    print_identity();
    explorer_init();
    print_snapshot();
    print_inputs();
    ol_wheel_init(&s_wheel, 3);
    help();

    uint32_t last_beat = 0;
    for (;;) {
        ol_bsp_watchdog_kick();
        explorer_poll();
        wheel_poll();
        switch (ol_uart_getc(CONSOLE)) {
        case 's': print_snapshot(); break;
        case 'v': print_inputs(); break;
        case 'u':
            con_printf("tirage HAUT activé (attention : peut changer l'état de lignes d'activation)\n");
            explorer_set_pull(OL_PULL_UP);
            break;
        case 'd':
            con_printf("tirage BAS activé (attention : peut changer l'état de lignes d'activation)\n");
            explorer_set_pull(OL_PULL_DOWN);
            break;
        case 'n': con_printf("aucun tirage\n"); explorer_set_pull(OL_PULL_NONE); break;
        case 'h': help(); break;
        default: break;
        }
        uint32_t now = ol_bsp_millis();
        if ((uint32_t)(now - last_beat) >= 10000u) {
            last_beat = now;
            con_printf("[%7lu ms] vivant\n", (unsigned long)now);
        }
        ol_bsp_delay_ms(2); /* échantillonnage ~500 Hz, suffisant pour une molette manuelle */
    }
}
