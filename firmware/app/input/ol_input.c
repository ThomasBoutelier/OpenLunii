/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_input.h"

#include <string.h>

const char *ol_event_name(ol_event_t evt)
{
    switch (evt) {
    case OL_EVT_NONE: return "NONE";
    case OL_EVT_WHEEL_CW: return "WHEEL_CW";
    case OL_EVT_WHEEL_CCW: return "WHEEL_CCW";
    case OL_EVT_OK: return "OK";
    case OL_EVT_OK_LONG: return "OK_LONG";
    case OL_EVT_PAUSE: return "PAUSE";
    case OL_EVT_PAUSE_LONG: return "PAUSE_LONG";
    case OL_EVT_HOME: return "HOME";
    case OL_EVT_HOME_LONG: return "HOME_LONG";
    }
    return "?";
}

static const ol_event_t k_short_evt[OL_BTN_COUNT] = {OL_EVT_HOME, OL_EVT_PAUSE, OL_EVT_OK};
static const ol_event_t k_long_evt[OL_BTN_COUNT] = {OL_EVT_HOME_LONG, OL_EVT_PAUSE_LONG,
                                                    OL_EVT_OK_LONG};

void ol_buttons_init(ol_buttons_t *b, uint16_t debounce_ms, uint16_t long_ms)
{
    *b = (ol_buttons_t){0};
    b->debounce_ms = debounce_ms;
    b->long_ms = long_ms;
}

static void push(ol_event_t *out, size_t max, size_t *n, ol_event_t e)
{
    if (*n < max) {
        out[(*n)++] = e;
    }
}

size_t ol_buttons_update(ol_buttons_t *b, uint32_t now_ms, uint8_t raw_pressed,
                         ol_event_t *out, size_t max)
{
    size_t n = 0;
    const uint8_t mask = (uint8_t)((1u << OL_BTN_COUNT) - 1u);
    raw_pressed &= mask;

    if (raw_pressed != b->raw) {
        b->raw = raw_pressed;
        b->raw_since_ms = now_ms;
    }

    /* Anti-rebond : l'état brut doit rester stable debounce_ms. */
    if (b->raw != b->stable && (uint32_t)(now_ms - b->raw_since_ms) >= b->debounce_ms) {
        uint8_t changed = (uint8_t)(b->raw ^ b->stable);
        for (unsigned i = 0; i < OL_BTN_COUNT; i++) {
            uint8_t bit = (uint8_t)(1u << i);
            if (!(changed & bit)) {
                continue;
            }
            if (b->raw & bit) {
                /* L'appui date du début de la stabilité, pas de sa confirmation. */
                b->pressed_at_ms[i] = b->raw_since_ms;
                b->long_fired &= (uint8_t)~bit;
            } else if (!(b->long_fired & bit)) {
                push(out, max, &n, k_short_evt[i]);
            }
        }
        b->stable = b->raw;
    }

    /* Appui long : émis pendant l'appui, une seule fois. */
    for (unsigned i = 0; i < OL_BTN_COUNT; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        if ((b->stable & bit) && !(b->long_fired & bit) &&
            (uint32_t)(now_ms - b->pressed_at_ms[i]) >= b->long_ms) {
            b->long_fired |= bit;
            push(out, max, &n, k_long_evt[i]);
        }
    }
    return n;
}

void ol_encoder_init(ol_encoder_t *e, uint8_t initial_ab, uint8_t steps_per_detent)
{
    e->prev_ab = initial_ab & 3u;
    e->accum = 0;
    e->steps_per_detent = (steps_per_detent == 0) ? 4 : steps_per_detent;
}

int ol_encoder_update(ol_encoder_t *e, uint8_t ab)
{
    /* Table indexée par (précédent << 2 | courant) : +1, -1, ou 0 (pas de
     * changement / transition invalide). Séquence horaire : 00->01->11->10. */
    static const int8_t k_table[16] = {
        0, +1, -1, 0,
        -1, 0, 0, +1,
        +1, 0, 0, -1,
        0, -1, +1, 0,
    };
    ab &= 3u;
    int8_t step = k_table[(e->prev_ab << 2) | ab];
    e->prev_ab = ab;
    if (step == 0) {
        return 0;
    }
    e->accum = (int8_t)(e->accum + step);
    if (e->accum >= (int8_t)e->steps_per_detent) {
        e->accum = 0;
        return +1;
    }
    if (e->accum <= -(int8_t)e->steps_per_detent) {
        e->accum = 0;
        return -1;
    }
    return 0;
}

/* ---- Molette à code absolu ------------------------------------------------ */

uint8_t ol_wheel_code_from_pins(bool pd10, bool pd11, bool pd12, bool pd13)
{
    /* Contacts actifs bas : un contact fermé (niveau bas) vaut 1. */
    return (uint8_t)((!pd12 ? 1u : 0u) | (!pd10 ? 2u : 0u) | (!pd13 ? 4u : 0u) | (!pd11 ? 8u : 0u));
}

uint8_t ol_wheel_code_from_gpiod(uint32_t idr)
{
    return ol_wheel_code_from_pins((idr >> 10) & 1u, (idr >> 11) & 1u, (idr >> 12) & 1u,
                                   (idr >> 13) & 1u);
}

void ol_wheel_init(ol_wheel_t *w, uint8_t stable_samples)
{
    memset(w, 0, sizeof *w);
    w->stable_samples = stable_samples ? stable_samples : 1u;
    w->candidate = 0xFFu;
}

int ol_wheel_update(ol_wheel_t *w, uint8_t code)
{
    if (code >= OL_WHEEL_POSITIONS) { /* code hors cycle : contact en transition */
        w->candidate = 0xFFu;
        w->count = 0;
        return 0;
    }
    if (w->synced && code == w->pos) { /* retour à la position acceptée */
        w->candidate = 0xFFu;
        w->count = 0;
        return 0;
    }
    if (code != w->candidate) {
        w->candidate = code;
        w->count = 0;
    }
    if (w->count < 0xFFu) w->count++;
    if (w->count < w->stable_samples) return 0;

    int step = 0;
    if (w->synced) {
        unsigned delta = (code + OL_WHEEL_POSITIONS - w->pos) % OL_WHEEL_POSITIONS;
        if (delta == 1u) step = 1;
        else if (delta == OL_WHEEL_POSITIONS - 1u) step = -1;
        /* 2..8 : lecture manquée, on se resynchronise sans événement */
    }
    w->pos = code;
    w->synced = true;
    w->candidate = 0xFFu;
    w->count = 0;
    return step;
}
