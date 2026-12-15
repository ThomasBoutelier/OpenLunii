/* SPDX-License-Identifier: GPL-3.0-only */
#include "sys/ol_sys.h"
#include "host_ports.h"
#include "ol_test.h"

/* Link instrumented descriptors into this executable's static registry. */
static char ol_trace[32];
static size_t ol_count;
static ol_sys_t ol_sys;

static void ol_record(char tag)
{
    if (ol_count + 1 < sizeof ol_trace) ol_trace[ol_count++] = tag;
    ol_trace[ol_count] = '\0';
}

static int ol_init(void *state, ol_sys_t *sys)
{
    unsigned char *byte = state;
    OL_CHECK(state == (void *)&sys->arena && *byte == 0);
    *byte = 42;
    ol_record('i');
    return OL_OK;
}

static void ol_activate(void *state, ol_sys_t *sys)
{
    OL_CHECK(sys->foreground != NULL && *(unsigned char *)state == 42);
    ol_record('a');
}

static void ol_suspend(void *state, ol_sys_t *sys)
{
    OL_CHECK(sys->foreground == &ol_audiobooks_app && *(unsigned char *)state == 42);
    ol_record('s');
}

static void ol_close(void *state, ol_sys_t *sys)
{
    OL_CHECK(sys->foreground == &ol_audiobooks_app && *(unsigned char *)state == 42);
    ol_record('c');
}

const ol_app_desc_t ol_audiobooks_app = {
    .id = "audiobooks", .state_size = sizeof(ol_audiobooks_state_t),
    .init = ol_init, .activate = ol_activate, .suspend = ol_suspend, .close = ol_close
};
const ol_app_desc_t ol_settings_app = {
    .id = "settings", .required_caps = OL_CAP_SCREEN_320X240 | OL_CAP_WHEEL_10POS,
    .state_size = sizeof(ol_settings_state_t), .init = ol_init, .activate = ol_activate
};

OL_TEST(lifecycle_and_arena)
{
    ol_sys = (ol_sys_t){.caps = OL_CAP_SCREEN_320X240};
    OL_CHECK_EQ_INT(sizeof ol_sys.arena, ol_audiobooks_app.state_size);
    OL_CHECK(ol_settings_app.state_size <= sizeof ol_sys.arena);
    OL_CHECK_EQ_INT(ol_sys_switch(&ol_sys, "audiobooks"), OL_OK);
    OL_CHECK_EQ_INT(ol_sys_switch(&ol_sys, "audiobooks"), OL_OK);
    OL_CHECK(ol_sys_find_app(&ol_sys, "settings") == NULL);
    OL_CHECK_EQ_INT(ol_sys_switch(&ol_sys, "settings"), OL_ERR_NOT_FOUND);
    OL_CHECK_EQ_INT(ol_sys_switch(&ol_sys, "missing"), OL_ERR_NOT_FOUND);
    OL_CHECK_EQ_STR(ol_trace, "ia");
    ol_sys.caps |= OL_CAP_WHEEL_10POS;
    OL_CHECK_EQ_INT(ol_sys_switch(&ol_sys, "settings"), OL_OK);
    OL_CHECK(ol_sys.foreground == &ol_settings_app);
    OL_CHECK_EQ_STR(ol_trace, "iascia");
}

OL_TEST(explicit_saves_are_immediate_periodic_ones_throttled_across_clock_wrap)
{
    host_fs_t fs;
    fake_audio_t audio;
    mem_slot_store_t slots;
    mem_slot_store_init(&slots);
    ol_app_ports_t ports = {host_fs_port(&fs, OL_FIXTURES_DIR "/sdcard"),
                            mem_slot_store_port(&slots), fake_audio_port(&audio)};
    uint32_t start = UINT32_MAX - 1000u;
    OL_CHECK_EQ_INT(ol_sys_init(&ol_sys, &ports, start, 0), OL_OK);
    /* Explicit events (ADR 0005) are written at once, even back to back. */
    ol_sys.player.on_progress(&ol_sys, "one", 0, 100, OL_SAVE_PAUSE);
    OL_CHECK_EQ_INT(slots.writes, 1);
    ol_sys.player.on_progress(&ol_sys, "one", 1, 200, OL_SAVE_SEEK);
    OL_CHECK_EQ_INT(slots.writes, 2);
    /* Nothing pending: power events do not write again. */
    ol_sys_power_event(&ol_sys, OL_POWER_SHUTDOWN, start);
    OL_CHECK_EQ_INT(slots.writes, 2);
    /* Periodic updates are coalesced until the interval elapses (clock wraps). */
    ol_sys.player.on_progress(&ol_sys, "one", 1, 300, OL_SAVE_PERIODIC);
    ol_sys_tick(&ol_sys, start + OL_AUTOSAVE_INTERVAL_MS - 1);
    OL_CHECK_EQ_INT(slots.writes, 2);
    OL_CHECK(ol_sys.progress.dirty);
    ol_sys_tick(&ol_sys, start + OL_AUTOSAVE_INTERVAL_MS);
    OL_CHECK_EQ_INT(slots.writes, 3);
    OL_CHECK(!ol_sys.progress.dirty);
    ol_progress_t loaded;
    OL_CHECK_EQ_INT(ol_progress_load(&loaded, ports.progress_store), OL_OK);
    const ol_progress_entry_t *entry = ol_progress_get(&loaded, "one");
    OL_CHECK(entry && entry->chapter == 1 && entry->position_ms == 300);
}

int main(void)
{
    return OL_RUN(lifecycle_and_arena, explicit_saves_are_immediate_periodic_ones_throttled_across_clock_wrap);
}
