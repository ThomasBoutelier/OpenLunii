/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Navigation de l'interface, indépendante du rendu.
 *
 * ol_ui_handle() transforme un événement d'entrée en (1) un changement
 * d'écran/sélection et (2) au plus une action à exécuter par l'application.
 * Le rendu (écran 320x240) lit l'état `ol_ui_t` ; il est implémenté ailleurs.
 *
 * Écrans (voir docs/architecture/ui-navigation.md) :
 *   LIBRARY  : carrousel de couvertures, un livre par écran
 *   PLAYER   : lecture en cours
 *   CHAPTERS : liste des chapitres du livre chargé
 *   SETTINGS : réglages
 */
#ifndef OL_UI_H
#define OL_UI_H

#include "../input/ol_input.h"

typedef enum {
    OL_SCREEN_LIBRARY = 0,
    OL_SCREEN_PLAYER,
    OL_SCREEN_CHAPTERS,
    OL_SCREEN_SETTINGS,
} ol_screen_t;

const char *ol_screen_name(ol_screen_t s);

typedef enum {
    OL_SETTING_SLEEP_TIMER = 0,
    OL_SETTING_SEEK_STEP,
    OL_SETTING_VOLUME,
    OL_SETTING_COUNT
} ol_setting_t;

typedef enum {
    OL_ACT_NONE = 0,
    OL_ACT_OPEN_BOOK,     /* arg = index dans la bibliothèque ; lance la lecture */
    OL_ACT_TOGGLE_PAUSE,
    OL_ACT_SEEK,          /* arg = delta en ms (signé) */
    OL_ACT_GOTO_CHAPTER,  /* arg = index de chapitre */
    OL_ACT_CYCLE_SLEEP_TIMER,
    OL_ACT_CYCLE_SETTING, /* arg = ol_setting_t */
} ol_action_type_t;

typedef struct {
    ol_action_type_t type;
    int32_t arg;
} ol_action_t;

/* Informations fournies par l'application à chaque événement. */
typedef struct {
    uint16_t book_count;
    int16_t current_book;   /* index du livre chargé, -1 si aucun */
    uint16_t chapter_count; /* du livre chargé */
    uint16_t current_chapter;
    uint32_t seek_step_ms;
} ol_ui_context_t;

typedef struct {
    ol_screen_t screen;
    ol_screen_t settings_return; /* écran à retrouver en quittant SETTINGS */
    uint16_t library_sel;
    uint16_t chapter_sel;
    uint16_t settings_sel;
} ol_ui_t;

void ol_ui_init(ol_ui_t *ui);
ol_action_t ol_ui_handle(ol_ui_t *ui, ol_event_t evt, const ol_ui_context_t *ctx);

#endif
