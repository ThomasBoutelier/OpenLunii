/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Machine à états du lecteur de livre audio, indépendante du matériel.
 *
 * Le lecteur pilote un "port audio" abstrait (ouvrir un fichier à une
 * position, lecture, pause, arrêt, position courante) et notifie la couche
 * application des changements de progression à sauvegarder.
 *
 *            load()                play()
 *   EMPTY ───────────► PAUSED ◄──────────► PLAYING
 *                         ▲     pause()       │ fin du dernier chapitre
 *                         │                   ▼
 *                         └──── play() ── FINISHED
 *   Toute erreur d'ouverture/décodage ─► ERROR (position conservée ;
 *   play() retente l'ouverture).
 */
#ifndef OL_PLAYER_H
#define OL_PLAYER_H

#include "../library/ol_book.h"

typedef enum {
    OL_PLAYER_EMPTY = 0, /* aucun livre chargé */
    OL_PLAYER_PAUSED,    /* livre chargé, à l'arrêt (état initial après load) */
    OL_PLAYER_PLAYING,
    OL_PLAYER_FINISHED,  /* fin du dernier chapitre atteinte */
    OL_PLAYER_ERROR,     /* fichier illisible : voir last_error */
} ol_player_state_t;

const char *ol_player_state_name(ol_player_state_t s);

/* Événements remontés par le décodeur / pilote audio. */
typedef enum {
    OL_AUDIO_EVT_END_OF_FILE,
    OL_AUDIO_EVT_DECODE_ERROR,
    OL_AUDIO_EVT_IO_ERROR,
} ol_audio_event_t;

typedef struct {
    void *ctx;
    /* Prépare la lecture de `path` à `start_ms` ; ne démarre pas le son. */
    int (*open)(void *ctx, const char *path, uint32_t start_ms);
    void (*start)(void *ctx);
    void (*pause)(void *ctx);
    void (*stop)(void *ctx); /* ferme le fichier */
    uint32_t (*position_ms)(void *ctx); /* position dans le fichier ouvert */
} ol_audio_port_t;

/* Raison d'une notification de progression : les "événements" justifient
 * une écriture immédiate, PERIODIC est soumis à limitation de fréquence. */
typedef enum {
    OL_SAVE_PERIODIC,
    OL_SAVE_PAUSE,
    OL_SAVE_CHAPTER,
    OL_SAVE_SEEK,
    OL_SAVE_FINISHED,
} ol_save_reason_t;

typedef void (*ol_progress_cb)(void *user, const char *book_id, uint16_t chapter,
                               uint32_t position_ms, ol_save_reason_t reason);

#define OL_PLAYER_PREV_RESTART_MS 3000u /* "précédent" après 3 s = début du chapitre */

typedef struct {
    ol_player_state_t state;
    ol_audio_port_t audio;
    ol_progress_cb on_progress;
    void *on_progress_user;
    const ol_book_t *book; /* non possédé : doit rester valide */
    uint16_t chapter;
    uint32_t paused_pos_ms; /* position mémorisée hors lecture */
    bool file_open;
    int last_error;
} ol_player_t;

void ol_player_init(ol_player_t *p, ol_audio_port_t audio, ol_progress_cb cb, void *user);

/* Charge un livre à une position (ex. progression sauvegardée), état PAUSED. */
int ol_player_load(ol_player_t *p, const ol_book_t *book, uint16_t chapter, uint32_t position_ms);
void ol_player_unload(ol_player_t *p);

int ol_player_play(ol_player_t *p);
void ol_player_pause(ol_player_t *p);
int ol_player_toggle(ol_player_t *p);

/* Déplacement relatif (ex. ±30 s) ; franchit les limites de chapitre. */
int ol_player_seek_relative(ol_player_t *p, int32_t delta_ms);
int ol_player_goto_chapter(ol_player_t *p, uint16_t chapter);
int ol_player_next_chapter(ol_player_t *p);
int ol_player_prev_chapter(ol_player_t *p);

void ol_player_on_audio_event(ol_player_t *p, ol_audio_event_t evt);

/* Position courante (chapitre + ms dans le chapitre, et absolue). */
uint16_t ol_player_chapter(const ol_player_t *p);
uint32_t ol_player_position_ms(const ol_player_t *p);
uint32_t ol_player_absolute_ms(const ol_player_t *p);

/* À appeler régulièrement : émet une notification PERIODIC pendant la lecture. */
void ol_player_tick(ol_player_t *p);

/* ---- Minuterie d'endormissement -------------------------------------- */

typedef struct {
    bool active;
    uint32_t deadline_ms;
    uint16_t minutes;
} ol_sleep_timer_t;

/* Cycle des valeurs proposées : 0 (désactivée), 15, 30, 45, 60 minutes. */
uint16_t ol_sleep_timer_next_value(uint16_t current_minutes);
void ol_sleep_timer_set(ol_sleep_timer_t *t, uint32_t now_ms, uint16_t minutes);
bool ol_sleep_timer_expired(ol_sleep_timer_t *t, uint32_t now_ms); /* vrai une seule fois */
uint32_t ol_sleep_timer_remaining_ms(const ol_sleep_timer_t *t, uint32_t now_ms);

#endif
