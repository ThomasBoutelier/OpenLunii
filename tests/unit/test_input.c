#include "input/ol_input.h"
#include "ol_test.h"

#define DEB 20
#define LONG 800
#define BIT(b) (uint8_t)(1u << (b))

static ol_buttons_t b;
static ol_event_t ev[8];

static size_t feed(uint32_t t, uint8_t raw) { return ol_buttons_update(&b, t, raw, ev, 8); }

OL_TEST(short_press_emitted_on_release)
{
    ol_buttons_init(&b, DEB, LONG);
    OL_CHECK_EQ_INT(feed(0, BIT(OL_BTN_OK)), 0);
    OL_CHECK_EQ_INT(feed(25, BIT(OL_BTN_OK)), 0); /* enfoncé, stable */
    OL_CHECK_EQ_INT(feed(200, 0), 0);             /* relâché, pas encore stable */
    OL_CHECK_EQ_INT(feed(225, 0), 1);
    OL_CHECK_EQ_INT(ev[0], OL_EVT_OK);
}

OL_TEST(bounce_is_filtered)
{
    ol_buttons_init(&b, DEB, LONG);
    /* Rebonds de 5 ms : jamais stable 20 ms -> aucun événement. */
    for (uint32_t t = 0; t < 100; t += 5) {
        OL_CHECK_EQ_INT(feed(t, (t / 5) % 2 ? BIT(OL_BTN_HOME) : 0), 0);
    }
    OL_CHECK_EQ_INT(feed(130, 0), 0);
}

OL_TEST(long_press_fires_once_while_held_and_no_short)
{
    ol_buttons_init(&b, DEB, LONG);
    feed(0, BIT(OL_BTN_PAUSE));
    feed(25, BIT(OL_BTN_PAUSE));
    OL_CHECK_EQ_INT(feed(700, BIT(OL_BTN_PAUSE)), 0);
    OL_CHECK_EQ_INT(feed(800, BIT(OL_BTN_PAUSE)), 1);
    OL_CHECK_EQ_INT(ev[0], OL_EVT_PAUSE_LONG);
    OL_CHECK_EQ_INT(feed(2000, BIT(OL_BTN_PAUSE)), 0); /* pas de répétition */
    feed(2100, 0);
    OL_CHECK_EQ_INT(feed(2130, 0), 0); /* pas d'appui court au relâchement */
}

OL_TEST(simultaneous_buttons)
{
    ol_buttons_init(&b, DEB, LONG);
    feed(0, BIT(OL_BTN_OK) | BIT(OL_BTN_HOME));
    feed(30, BIT(OL_BTN_OK) | BIT(OL_BTN_HOME));
    feed(100, 0);
    OL_CHECK_EQ_INT(feed(130, 0), 2);
    OL_CHECK(ev[0] == OL_EVT_HOME || ev[1] == OL_EVT_HOME);
    OL_CHECK(ev[0] == OL_EVT_OK || ev[1] == OL_EVT_OK);
}

OL_TEST(timestamp_wraparound)
{
    ol_buttons_init(&b, DEB, LONG);
    uint32_t t0 = 0xFFFFFF00u;
    feed(t0, BIT(OL_BTN_OK));
    feed(t0 + 30, BIT(OL_BTN_OK));
    OL_CHECK_EQ_INT(feed(t0 + 900, BIT(OL_BTN_OK)), 1); /* traverse 2^32 */
    OL_CHECK_EQ_INT(ev[0], OL_EVT_OK_LONG);
}

OL_TEST(encoder_full_quadrature)
{
    ol_encoder_t e;
    ol_encoder_init(&e, 0, 4);
    const uint8_t cw[] = {1, 3, 2, 0};
    int sum = 0;
    for (int i = 0; i < 4; i++) sum += ol_encoder_update(&e, cw[i]);
    OL_CHECK_EQ_INT(sum, 1);
    const uint8_t ccw[] = {2, 3, 1, 0};
    sum = 0;
    for (int i = 0; i < 4; i++) sum += ol_encoder_update(&e, ccw[i]);
    OL_CHECK_EQ_INT(sum, -1);
}

OL_TEST(encoder_ignores_invalid_and_jitter)
{
    ol_encoder_t e;
    ol_encoder_init(&e, 0, 4);
    OL_CHECK_EQ_INT(ol_encoder_update(&e, 3), 0); /* saut 00->11 : invalide */
    /* Oscillation 00<->01 : jamais un cran complet. */
    ol_encoder_init(&e, 0, 4);
    int sum = 0;
    for (int i = 0; i < 10; i++) sum += ol_encoder_update(&e, (uint8_t)(i % 2 ? 0 : 1));
    OL_CHECK_EQ_INT(sum, 0);
}

OL_TEST(encoder_one_step_per_detent)
{
    ol_encoder_t e;
    ol_encoder_init(&e, 0, 1);
    OL_CHECK_EQ_INT(ol_encoder_update(&e, 1), 1);
    OL_CHECK_EQ_INT(ol_encoder_update(&e, 0), -1);
}

int main(void)
{
    return OL_RUN(short_press_emitted_on_release, bounce_is_filtered,
                  long_press_fires_once_while_held_and_no_short, simultaneous_buttons,
                  timestamp_wraparound, encoder_full_quadrature, encoder_ignores_invalid_and_jitter,
                  encoder_one_step_per_detent);
}
