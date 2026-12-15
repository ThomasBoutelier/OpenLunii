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

#endif
