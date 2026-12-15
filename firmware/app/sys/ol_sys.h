/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_SYS_H
#define OL_SYS_H

#include "gfx/ol_bmp.h"
#include "library/ol_library.h"
#include "player/ol_player.h"
#include "progress/ol_progress.h"
#include "ui/ol_ui.h"

#define OL_AUTOSAVE_INTERVAL_MS 30000u

enum {
    OL_CAP_SCREEN_320X240 = 1u << 0,
    OL_CAP_WHEEL_10POS = 1u << 1,
    OL_CAP_VOLUME_POT = 1u << 2,
    OL_CAP_JACK_DETECT = 1u << 3,
    OL_CAP_WIFI = 1u << 4,
    OL_CAP_BLE = 1u << 5,
    OL_CAP_NFC = 1u << 6,
    OL_CAP_USB_MSC = 1u << 7
};

typedef struct ol_sys ol_sys_t;
/* init is required. Other callbacks may be NULL. Only init can fail. */
typedef struct ol_app_desc {
    const char *id;
    const char *name;
    uint32_t required_caps;
    size_t state_size;
    int (*init)(void *, ol_sys_t *);
    void (*activate)(void *, ol_sys_t *);
    bool (*event)(void *, ol_sys_t *, ol_event_t);
    void (*update)(void *, ol_sys_t *, uint32_t);
    void (*render)(void *, ol_sys_t *, ol_gfx_band_t *);
    void (*suspend)(void *, ol_sys_t *);
    void (*close)(void *, ol_sys_t *);
} ol_app_desc_t;

typedef struct {
    ol_ui_t ui;
    char cover_path[OL_PATH_MAX];
    ol_bmp_t cover;
    bool has_cover;
    uint32_t frame_position;
} ol_audiobooks_state_t;

typedef struct { ol_ui_t ui; } ol_settings_state_t;

typedef union {
    ol_audiobooks_state_t audiobooks;
    ol_settings_state_t settings;
} ol_app_arena_t;

_Static_assert(sizeof(ol_app_arena_t) == sizeof(ol_audiobooks_state_t),
               "The arena must match the largest registered app");

extern const ol_app_desc_t ol_audiobooks_app;
extern const ol_app_desc_t ol_settings_app;

typedef struct {
    ol_fs_port_t fs;
    ol_slot_store_t progress_store;
    ol_audio_port_t audio;
} ol_app_ports_t;

typedef enum {
    OL_POWER_LOW_BATTERY,
    OL_POWER_SHUTDOWN,
    OL_POWER_BATTERY_OK
} ol_power_event_t;

/* Allocate one system statically. Playback services outlive the foreground app. */
struct ol_sys {
    ol_app_ports_t ports;
    ol_library_t library;
    ol_library_scratch_t scratch;
    ol_book_t book;
    int16_t current_book;
    ol_player_t player;
    ol_progress_t progress;
    ol_sleep_timer_t sleep;
    uint32_t seek_step_ms;
    uint32_t now_ms;
    uint32_t last_attempt_ms;
    uint32_t save_count;
    bool write_attempted;
    uint8_t volume;
    bool low_battery;
    int last_error;
    uint32_t caps;
    const ol_app_desc_t *foreground;
    ol_app_arena_t arena;
    bool library_ready;
    ol_ui_t resume_ui;
    bool dirty;
};

int ol_sys_init(ol_sys_t *sys, const ol_app_ports_t *ports, uint32_t now_ms, uint32_t caps);
const ol_app_desc_t *ol_sys_find_app(const ol_sys_t *sys, const char *id);
int ol_sys_switch(ol_sys_t *sys, const char *id);
void ol_sys_handle_event(ol_sys_t *sys, ol_event_t evt, uint32_t now_ms);
void ol_sys_tick(ol_sys_t *sys, uint32_t now_ms);
void ol_sys_audio_event(ol_sys_t *sys, ol_audio_event_t evt, uint32_t now_ms);
void ol_sys_power_event(ol_sys_t *sys, ol_power_event_t evt, uint32_t now_ms);
void ol_sys_volume_event(ol_sys_t *sys, int percent);
void ol_sys_cycle_sleep(ol_sys_t *sys);

#endif
