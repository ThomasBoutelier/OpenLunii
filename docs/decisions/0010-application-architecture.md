# 0010 — From an audiobook player to an application platform

Status: accepted (2026-12-15). Implementation is incremental; step 1 only
is scheduled before the hardware milestones.

## Context

OpenLunii's goal is now to be "the open-source audio platform for kids"
(a Rockbox-like firmware for Lunii storytellers). The audiobook player must
become *one application* of the firmware instead of being its core.
Constraints are unchanged and take priority: 256 KiB RAM, ≤ 256 KiB of
QSPI flash for the main image (ADR 0008), no dynamic allocation, no RTOS
(ADR 0003), V2 bring-up first.

## Audit of the current code (iteration 2)

| Module | Today | Reusable as | Audiobook-specific coupling |
|---|---|---|---|
| `input/ol_input` | debounce, long press, quadrature encoder, 10-position wheel | **Input** service | none |
| `progress/ol_progress` | A/B slots + sequence + CRC, 64 entries keyed by id | **Persistence** service (+ progress store) | field names only |
| `audio/ol_mp3`, `audio/ol_pcm` | streaming MP3 decode, PCM → DAC | **Audio Engine** | none |
| `player/ol_player` | state machine, seek across chapters, sleep timer | **Media Engine** | takes an `ol_book_t` (chapters = files) |
| `library/*` | `/audiobooks` scan, `metadata.json` | Audiobooks app + future media library | strong |
| `ui/ol_ui` | 4 screens, event → action mapping | Audiobooks app UI | strong |
| `gfx/*` (`ol_gfx`, `ol_bmp`, `ol_render`) | band renderer, text, BMP | **Graphics** service (`ol_gfx`, `ol_bmp`); `ol_render` is app UI | `ol_render` only |
| `net/*` (in progress) | HTTP, Audiobookshelf client | **Networking** service + ABS client | none |
| `ol_app` | composition root: wires everything, save policy, sleep timer, power events | splits into **system core** + **audiobooks app** | mixes both |
| ports (`ol_fs_port_t`, `ol_audio_port_t`, `ol_slot_store_t`, `ol_net_port_t`) | hardware abstraction | **Drivers / HAL** boundary | none |

Conclusion: most of the code is already service-shaped; the coupling is
concentrated in `ol_app`, `ui/ol_ui`, `gfx/ol_render` and the player's
dependency on `ol_book_t`. A full rewrite is not needed.

## Decision

### Layers

```
 apps/          audiobooks · settings · launcher · (podcasts, music, noise… later)
 ───────────── app API (ol_app_api.h) — stable surface, future SDK ─────────────
 sys/           system core: app manager, event dispatch, power, settings, timers
 services       audio engine · media engine · graphics · input · storage ·
                persistence · networking · power
 ───────────── ports (hal/) ────────────────────────────────────────────────────
 drivers        STM32 (firmware/drivers, bsp, boards) │ desktop (simulator/ports)
```

Everything above the ports stays portable C11, compiled for the host
(tests, simulator) and for Cortex-M7. Directory layout keeps
`firmware/app/` as the portable root (minimal churn):
`firmware/app/sys/` (core), `firmware/app/apps/<name>/` (applications),
existing service directories unchanged.

### Applications

Statically compiled, registered in a constant table:

```c
typedef struct ol_app_desc {
    const char *id;            /* "audiobooks" */
    const char *name;          /* UTF-8, shown by the launcher */
    uint32_t required_caps;    /* OL_CAP_* bits, see below */
    size_t state_size;         /* bytes taken from the shared app arena */
    int  (*init)(void *state, ol_sys_t *sys);      /* arena just assigned */
    void (*activate)(void *state, ol_sys_t *sys);  /* becomes foreground */
    bool (*event)(void *state, ol_sys_t *sys, ol_event_t evt); /* true = consumed */
    void (*update)(void *state, ol_sys_t *sys, uint32_t now_ms);
    void (*render)(void *state, ol_sys_t *sys, ol_gfx_band_t *band);
    void (*suspend)(void *state, ol_sys_t *sys);   /* persist, leaves foreground */
    void (*close)(void *state, ol_sys_t *sys);     /* shutdown */
} ol_app_desc_t;
```

- **One foreground app** at a time. Its state lives in a single static
  **app arena** sized to the largest `state_size` (compile-time check);
  switching app = `suspend` + `close` of the old one, `init` + `activate`
  of the new one. This caps RAM regardless of the number of apps.
- Long-lived state that must survive app switches (current playback,
  queue, volume) lives in **services**, not in apps: e.g. an audiobook
  keeps playing while the settings app is open.
- No native plugin loading. Future community apps are added at build time.
  A scripted/bytecode app runtime may be studied later (not before the
  hardware milestones).

### System core (`ol_sys_t`)

Owns ports, services, time, settings and the app manager; implements the
global policies:
- global inputs: side wheel = volume, power/shutdown, long HOME = launcher
  (or settings while only one user app exists), sleep timer;
- save policy (event-driven + ≤ 1 write / 30 s, ADR 0005);
- power: low battery, shutdown, watchdog kick;
- redraw scheduling: an app marks itself dirty; the core renders by bands.

### Services (existing code, progressively wrapped)

| Service | Built from | Notes |
|---|---|---|
| Audio Engine | `ol_mp3`, `ol_pcm`, audio port | decode, output, volume, buffers |
| Media Engine | `ol_player` | plays a **playlist** of segments (files) with optional chapter marks; progress callbacks; shared by audiobooks, podcasts, music, noise |
| Graphics | `ol_gfx`, `ol_bmp` | primitives, text, images, band rendering |
| Input | `ol_input` | buttons, 10-position wheel, long presses |
| Storage | `ol_fs_port_t` | files (read, read_at, list; write later) |
| Persistence | `ol_progress` + slot store | power-cut-safe records |
| Networking | `ol_net`, `ol_http` | transports (ADR 0009) |
| Power | new, small | battery level, shutdown, sleep |
| Timers, Settings | new, small | sleep timer, persisted settings |

### Capabilities per model

`OL_CAP_*` bits describe the running hardware: `SCREEN_320x240`,
`WHEEL_10POS`, `VOLUME_POT`, `JACK_DETECT`, `WIFI` (V3), `BLE` (V3),
`NFC`, `USB_MSC`. Apps declare `required_caps`; the launcher hides apps
whose requirements are not met; the simulator can emulate each model.

## Migration plan (each step keeps all tests green)

1. **Step 1 (now, small):** add `sys/` with `ol_sys_t`, the app descriptor,
   the arena and the capability bits; wrap the current `ol_app` logic as
   the `audiobooks` app plus a minimal `settings` app; move global
   policies (volume, power, save throttling, sleep timer) into the core;
   keep the existing behaviour and tests (adapted, never deleted).
2. **Step 2 (after milestone 2, MP3 on hardware):** generalise
   `ol_player` to playlists of segments + chapter marks (ADR 0011);
   extract the Media Engine service.
3. **Step 3:** media library (podcasts, music) per ADR 0011; launcher when
   more than one user app exists.
4. **Step 4:** document the app API as an SDK; simulator as the
   development environment for apps.

## Consequences

- RAM: one arena (≈ size of the audiobook UI state) instead of the sum of
  all apps; services stay resident.
- Flash: every app is linked in; the memory budget check (iteration 2)
  must report per-app sizes.
- The firmware milestones (code in RAM, MP3 from SD, installable image)
  are not delayed: step 1 is a refactor of portable code only.
