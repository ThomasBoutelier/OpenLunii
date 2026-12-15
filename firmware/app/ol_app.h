/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Racine de composition de l'application, indépendante du matériel.
 *
 * Relie bibliothèque, lecteur, progression, interface et minuterie, et
 * applique la politique de sauvegarde :
 *  - écriture immédiate sur événement (pause, changement de chapitre, saut,
 *    fin de livre, batterie faible, minuterie) ;
 *  - pendant la lecture, au plus une écriture toutes les
 *    OL_AUTOSAVE_INTERVAL_MS (perte maximale en cas de coupure brutale).
 *
 * Utilisée telle quelle par le firmware, le simulateur et les tests.
 * Une instance occupe ~51 Ko sur Cortex-M7 (dont 26 Ko de tampon de
 * lecture JSON) : l'allouer statiquement.
 */
#ifndef OL_APP_H
#define OL_APP_H

#include "library/ol_library.h"
#include "player/ol_player.h"
#include "progress/ol_progress.h"
#include "ui/ol_ui.h"

#ifndef OL_AUTOSAVE_INTERVAL_MS
#define OL_AUTOSAVE_INTERVAL_MS 30000u
#endif

typedef struct {
    ol_fs_port_t fs;
    ol_slot_store_t progress_store;
    ol_audio_port_t audio;
} ol_app_ports_t;

typedef enum {
    OL_POWER_LOW_BATTERY, /* sauvegarder et mettre en pause */
    OL_POWER_SHUTDOWN,    /* arrêt demandé : sauvegarder */
    OL_POWER_BATTERY_OK,  /* niveau revenu à la normale */
} ol_power_event_t;

typedef struct {
    ol_app_ports_t ports;
    ol_library_t library;
    ol_library_scratch_t scratch;
    ol_book_t book;        /* livre chargé dans le lecteur */
    int16_t current_book;  /* index dans library, -1 si aucun */
    ol_player_t player;
    ol_progress_t progress;
    ol_ui_t ui;
    ol_sleep_timer_t sleep;
    uint32_t seek_step_ms;
    uint32_t now_ms;
    uint32_t last_commit_ms;
    uint8_t volume; /* pourcentage */
    bool low_battery;
    int last_error;
    uint32_t save_count; /* écritures effectives (statistique/tests) */
} ol_app_t;

int ol_app_init(ol_app_t *app, const ol_app_ports_t *ports, uint32_t now_ms);
void ol_app_handle_event(ol_app_t *app, ol_event_t evt, uint32_t now_ms);
void ol_app_tick(ol_app_t *app, uint32_t now_ms);
void ol_app_audio_event(ol_app_t *app, ol_audio_event_t evt, uint32_t now_ms);
void ol_app_power_event(ol_app_t *app, ol_power_event_t evt, uint32_t now_ms);

void ol_app_volume_event(ol_app_t *app, int percent);
const ol_book_summary_t *ol_app_selected_book(const ol_app_t *app);

/* Contexte fourni à l'UI (exposé pour le rendu et les tests). */
ol_ui_context_t ol_app_ui_context(const ol_app_t *app);

#endif
