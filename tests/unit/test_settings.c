/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_app.h"
#include "ol_test.h"

OL_TEST(settings_controls)
{
    static ol_sys_t sys = {.caps = OL_CAP_SCREEN_320X240, .seek_step_ms = 30000u};
    ol_sys_handle_event(&sys, OL_EVT_HOME_LONG, 1000);
    OL_CHECK(sys.foreground == &ol_settings_app && sys.dirty);
    OL_CHECK(ol_settings_app.state_size <= sizeof sys.arena);
    ol_sys_handle_event(&sys, OL_EVT_OK, 1000);
    OL_CHECK_EQ_INT(ol_sleep_timer_remaining_ms(&sys.sleep, 2000), 899000);
    ol_sys_handle_event(&sys, OL_EVT_WHEEL_CW, 2000);
    ol_sys_handle_event(&sys, OL_EVT_OK, 2000);
    OL_CHECK_EQ_INT(sys.seek_step_ms, 60000);
    ol_sys_handle_event(&sys, OL_EVT_WHEEL_CW, 2000);
    ol_sys_volume_event(&sys, 99);
    ol_sys_handle_event(&sys, OL_EVT_OK, 2000);
    OL_CHECK_EQ_INT(sys.volume, 100);
    ol_sys_handle_event(&sys, OL_EVT_HOME_LONG, 2000);
    OL_CHECK_EQ_INT(ol_app_ui(&sys)->settings_sel, OL_SETTING_VOLUME);
    ol_sys_tick(&sys, 901000);
    OL_CHECK(!sys.sleep.active);
}

int main(void) { return OL_RUN(settings_controls); }
