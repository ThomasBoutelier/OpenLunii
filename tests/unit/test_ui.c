/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_test.h"
#include "ui/ol_ui.h"

static ol_ui_t ui;
static ol_ui_context_t ctx;

static void setup(void)
{
    ol_ui_init(&ui);
    ctx = (ol_ui_context_t){.book_count = 3, .current_book = -1, .seek_step_ms = 30000};
}

static ol_action_t ev(ol_event_t e) { return ol_ui_handle(&ui, e, &ctx); }

OL_TEST(library_wheel_wraps)
{
    setup();
    ev(OL_EVT_WHEEL_CCW);
    OL_CHECK_EQ_INT(ui.library_sel, 2);
    ev(OL_EVT_WHEEL_CW);
    ev(OL_EVT_WHEEL_CW);
    OL_CHECK_EQ_INT(ui.library_sel, 1);
}

OL_TEST(library_ok_opens_book_and_shows_player)
{
    setup();
    ev(OL_EVT_WHEEL_CW);
    ol_action_t a = ev(OL_EVT_OK);
    OL_CHECK_EQ_INT(a.type, OL_ACT_OPEN_BOOK);
    OL_CHECK_EQ_INT(a.arg, 1);
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_PLAYER);
}

OL_TEST(empty_library_does_nothing)
{
    setup();
    ctx.book_count = 0;
    OL_CHECK_EQ_INT(ev(OL_EVT_OK).type, OL_ACT_NONE);
    OL_CHECK_EQ_INT(ev(OL_EVT_PAUSE).type, OL_ACT_NONE);
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_LIBRARY);
}

OL_TEST(player_controls)
{
    setup();
    ev(OL_EVT_OK);
    ctx.current_book = 0;
    ctx.chapter_count = 5;
    ctx.current_chapter = 3;
    ol_action_t a = ev(OL_EVT_WHEEL_CW);
    OL_CHECK(a.type == OL_ACT_SEEK && a.arg == 30000);
    a = ev(OL_EVT_WHEEL_CCW);
    OL_CHECK(a.type == OL_ACT_SEEK && a.arg == -30000);
    OL_CHECK_EQ_INT(ev(OL_EVT_PAUSE).type, OL_ACT_TOGGLE_PAUSE);
    OL_CHECK_EQ_INT(ev(OL_EVT_PAUSE_LONG).type, OL_ACT_CYCLE_SLEEP_TIMER);
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_PLAYER);
}

OL_TEST(chapters_list_selects_and_returns)
{
    setup();
    ev(OL_EVT_OK);
    ctx.current_book = 0;
    ctx.chapter_count = 5;
    ctx.current_chapter = 3;
    ev(OL_EVT_OK);
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_CHAPTERS);
    OL_CHECK_EQ_INT(ui.chapter_sel, 3); /* positionné sur le chapitre en cours */
    ev(OL_EVT_WHEEL_CW);
    ev(OL_EVT_WHEEL_CW);
    OL_CHECK_EQ_INT(ui.chapter_sel, 0); /* bouclage */
    ol_action_t a = ev(OL_EVT_OK);
    OL_CHECK(a.type == OL_ACT_GOTO_CHAPTER && a.arg == 0);
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_PLAYER);
    ev(OL_EVT_OK);
    OL_CHECK_EQ_INT(ev(OL_EVT_HOME).type, OL_ACT_NONE); /* retour sans changement */
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_PLAYER);
    /* Pause reste active depuis la liste des chapitres. */
    ev(OL_EVT_OK);
    OL_CHECK_EQ_INT(ev(OL_EVT_PAUSE).type, OL_ACT_TOGGLE_PAUSE);
}

OL_TEST(home_navigation)
{
    setup();
    ev(OL_EVT_WHEEL_CW);
    ev(OL_EVT_WHEEL_CW);
    ev(OL_EVT_OK); /* livre 2 */
    ctx.current_book = 2;
    ctx.chapter_count = 1;
    ev(OL_EVT_WHEEL_CCW);
    ev(OL_EVT_HOME);
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_LIBRARY);
    OL_CHECK_EQ_INT(ui.library_sel, 2); /* sur le livre en cours */
    ev(OL_EVT_WHEEL_CW);
    ev(OL_EVT_HOME); /* maison depuis la bibliothèque : retour au lecteur */
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_PLAYER);
}

OL_TEST(settings_open_cycle_and_return)
{
    setup();
    ev(OL_EVT_OK);
    ctx.current_book = 0;
    ev(OL_EVT_HOME_LONG);
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_SETTINGS);
    ol_action_t a = ev(OL_EVT_OK);
    OL_CHECK(a.type == OL_ACT_CYCLE_SETTING && a.arg == OL_SETTING_SLEEP_TIMER);
    ev(OL_EVT_WHEEL_CW);
    a = ev(OL_EVT_OK);
    OL_CHECK(a.type == OL_ACT_CYCLE_SETTING && a.arg == OL_SETTING_SEEK_STEP);
    OL_CHECK_EQ_INT(ev(OL_EVT_PAUSE).type, OL_ACT_NONE); /* pause = retour ici */
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_PLAYER);
    ev(OL_EVT_HOME_LONG);
    ev(OL_EVT_HOME_LONG); /* déjà dans les réglages : sans effet */
    ev(OL_EVT_HOME);
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_PLAYER);
}

OL_TEST(player_without_book_falls_back_to_library)
{
    setup();
    ui.screen = OL_SCREEN_PLAYER;
    ev(OL_EVT_OK);
    OL_CHECK_EQ_INT(ui.screen, OL_SCREEN_LIBRARY);
}

int main(void)
{
    return OL_RUN(library_wheel_wraps, library_ok_opens_book_and_shows_player,
                  empty_library_does_nothing, player_controls, chapters_list_selects_and_returns,
                  home_navigation, settings_open_cycle_and_return,
                  player_without_book_falls_back_to_library);
}
