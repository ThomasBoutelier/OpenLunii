/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Traitement des entrées physiques, indépendant du matériel :
 *  - anti-rebond des boutons, détection appui court / appui long ;
 *  - décodage d'un encodeur rotatif en quadrature ;
 *  - événements logiques consommés par l'interface (ol_event_t).
 *
 * Le pilote matériel fournit seulement des échantillons bruts (masque de
 * boutons enfoncés, bits A/B de l'encodeur) avec un horodatage en ms.
 */
#ifndef OL_INPUT_H
#define OL_INPUT_H

#include "../core/ol_common.h"

/* Boutons logiques. La correspondance broche -> bouton est propre à chaque carte. */
typedef enum {
    OL_BTN_HOME = 0,
    OL_BTN_PAUSE = 1,
    OL_BTN_OK = 2,
    OL_BTN_COUNT
} ol_button_t;

/* Événements logiques de l'interface. */
typedef enum {
    OL_EVT_NONE = 0,
    OL_EVT_WHEEL_CW,   /* molette, sens horaire (un cran) */
    OL_EVT_WHEEL_CCW,  /* molette, sens anti-horaire */
    OL_EVT_OK,
    OL_EVT_OK_LONG,
    OL_EVT_PAUSE,
    OL_EVT_PAUSE_LONG,
    OL_EVT_HOME,
    OL_EVT_HOME_LONG,
} ol_event_t;

const char *ol_event_name(ol_event_t evt);

/* ---- Boutons ---------------------------------------------------------- */

typedef struct {
    uint16_t debounce_ms;  /* durée de stabilité exigée */
    uint16_t long_ms;      /* seuil d'appui long */
    uint8_t raw;           /* dernier échantillon brut */
    uint8_t stable;        /* état stable après anti-rebond (bit = enfoncé) */
    uint8_t long_fired;    /* appui long déjà émis pour ce bouton */
    uint32_t raw_since_ms; /* instant du dernier changement brut */
    uint32_t pressed_at_ms[OL_BTN_COUNT];
} ol_buttons_t;

void ol_buttons_init(ol_buttons_t *b, uint16_t debounce_ms, uint16_t long_ms);

/*
 * Fournit un échantillon (bit i = bouton i enfoncé) et écrit au plus `max`
 * événements dans `out`. Règles :
 *  - appui court émis au relâchement si la durée < long_ms ;
 *  - appui long émis une seule fois dès que long_ms est atteint (pendant
 *    l'appui), aucun appui court n'est émis au relâchement.
 * Retourne le nombre d'événements écrits.
 */
size_t ol_buttons_update(ol_buttons_t *b, uint32_t now_ms, uint8_t raw_pressed,
                         ol_event_t *out, size_t max);

/* ---- Encodeur en quadrature ------------------------------------------ */

typedef struct {
    uint8_t prev_ab;      /* état précédent des deux voies (bit1 = A, bit0 = B) */
    int8_t accum;         /* transitions accumulées depuis le dernier cran */
    uint8_t steps_per_detent;
} ol_encoder_t;

/* steps_per_detent : 4 (quadrature complète), 2 ou 1 selon le composant. */
void ol_encoder_init(ol_encoder_t *e, uint8_t initial_ab, uint8_t steps_per_detent);

/* Retourne +1 (horaire), -1 (anti-horaire) ou 0. Les transitions
 * invalides (rebond sautant un état) sont ignorées. */
int ol_encoder_update(ol_encoder_t *e, uint8_t ab);

/* ---- Molette Lunii : code absolu à 10 positions --------------------------
 * Faits (DOC-D, firmware officiel V2 2.22, voir
 * docs/hardware/legacy/lunii-v2/hardware.md) : quatre contacts actifs bas
 * PD10..PD13 forment, après inversion, un code 4 bits dont les valeurs
 * valides 0..9 se succèdent cycliquement. Un cran = ±1 modulo 10.
 * Implémentation propre : un code doit être lu `stable_samples` fois de suite
 * avant d'être accepté ; un saut de 2 à 8 positions (lecture manquée) est
 * ignoré sans événement et resynchronise la position ; les codes 10..15
 * sont ignorés. Sens : +1 correspond au passage 0 -> 1 (événement « droite »
 * du firmware officiel) — correspondance avec le sens physique : HYP. */
typedef struct {
    uint8_t pos;            /* dernière position acceptée (0..9) */
    uint8_t candidate;      /* code en cours de confirmation */
    uint8_t count;          /* lectures concordantes du candidat */
    uint8_t stable_samples; /* lectures requises (>= 1) */
    bool synced;            /* une position a été acceptée */
} ol_wheel_t;

#define OL_WHEEL_POSITIONS 10u

/* Code à partir des niveaux électriques (true = niveau haut = contact ouvert).
 * bit 0 = PD12, bit 1 = PD10, bit 2 = PD13, bit 3 = PD11. */
uint8_t ol_wheel_code_from_pins(bool pd10, bool pd11, bool pd12, bool pd13);
/* Même chose depuis l'IDR du port D (bits 10..13). */
uint8_t ol_wheel_code_from_gpiod(uint32_t idr);

void ol_wheel_init(ol_wheel_t *w, uint8_t stable_samples);
/* Retourne +1, -1 ou 0. À appeler à intervalle régulier (ex. 2 à 10 ms). */
int ol_wheel_update(ol_wheel_t *w, uint8_t code);

#endif
