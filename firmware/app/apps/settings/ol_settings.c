/* SPDX-License-Identifier: GPL-3.0-only */
#include "gfx/ol_render.h"

static int ol_init(void *state, ol_sys_t *sys)
{
    ol_settings_state_t *settings = state;
    settings->ui.screen = OL_SCREEN_SETTINGS;
    settings->ui.settings_return = sys->resume_ui.screen;
    return OL_OK;
}

static bool ol_event(void *state, ol_sys_t *sys, ol_event_t evt)
{
    ol_settings_state_t *settings = state;
    ol_ui_context_t ctx = ol_app_ui_context(sys);
    ol_action_t action = ol_ui_handle(&settings->ui, evt, &ctx);
    if (settings->ui.screen != OL_SCREEN_SETTINGS) {
        return ol_sys_switch(sys, "audiobooks") == OL_OK;
    }
    if (action.type != OL_ACT_CYCLE_SETTING)
        return evt == OL_EVT_WHEEL_CW || evt == OL_EVT_WHEEL_CCW;

    switch (action.arg) {
    case OL_SETTING_SLEEP_TIMER:
        ol_sys_cycle_sleep(sys);
        break;
    case OL_SETTING_SEEK_STEP:
        if (sys->seek_step_ms == 10000u) sys->seek_step_ms = 30000u;
        else if (sys->seek_step_ms == 30000u) sys->seek_step_ms = 60000u;
        else sys->seek_step_ms = 10000u;
        break;
    case OL_SETTING_VOLUME:
        ol_sys_volume_event(sys, sys->volume == 100 ? 0 : sys->volume + 5);
        break;
    }
    return true;
}

const ol_app_desc_t ol_settings_app = {
    .id = "settings", .name = "Réglages", .required_caps = OL_CAP_SCREEN_320X240,
    .state_size = sizeof(ol_settings_state_t), .init = ol_init, .event = ol_event,
    .render = ol_render_settings
};
