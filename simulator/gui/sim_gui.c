/* SPDX-License-Identifier: GPL-3.0-only */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "host_ports.h"
#include "ol_ppm.h"
#include "sdl_audio.h"

#define OL_PANEL_W 370
#define OL_PANEL_H 106
#define OL_PANEL_Y 264
static const SDL_Rect ol_screen = {25, 16, 320, 240};
static const SDL_Rect ol_keys[] = {{14,5,66,23}, {86,5,70,23}, {162,5,58,23}};
static const SDL_Rect ol_wheel = {240,2,112,30};

typedef struct {
    ol_app_t app;
    ol_app_ports_t ports;
    ol_sdl_audio_t audio;
    ol_buttons_t buttons;
    uint8_t mouse;
    uint32_t now;
    bool running, fast;
    SDL_Texture *screen;
    bool failed;
} ol_gui_t;

static void ol_boot(ol_gui_t *g)
{
    g->ports.audio.stop(g->ports.audio.ctx);
    g->now = 0;
    g->mouse = 0;
    g->fast = false;
    ol_buttons_init(&g->buttons, 20, 800);
    g->failed = ol_app_init(&g->app, &g->ports, 0) != OL_OK;
}

static void ol_upload(void *ctx, const ol_gfx_band_t *b)
{
    ol_gui_t *g = ctx;
    SDL_Rect dst = {0, b->y0, b->w, b->h};
    if (SDL_UpdateTexture(g->screen, &dst, b->px, b->w*2)) g->failed = true;
}

static SDL_Texture *ol_panel(SDL_Renderer *renderer)
{
    static uint16_t pixels[OL_PANEL_W * OL_PANEL_H];
    ol_gfx_band_t b = {pixels, OL_PANEL_W, 0, OL_PANEL_H};
    uint16_t shell = OL_RGB565(236,156,98), ink = OL_RGB565(27,42,55);
    ol_gfx_fill_rect(&b, 0, 0, b.w, b.h, shell);
    const char *names[] = {"Maison", "Pause", "OK"};
    for (int i = 0; i < OL_BTN_COUNT; i++) {
        SDL_Rect r = ol_keys[i];
        ol_gfx_fill_rect(&b, r.x, r.y, r.w, r.h, ink);
        ol_gfx_draw_text(&b, r.x+(r.w-(int)strlen(names[i])*8)/2, r.y+8, names[i], 1, r.w, 0xffff);
    }
    /* Molette ovale avec deux zones cliquables. */
    for (int y = -14; y <= 14; y++)
        for (int x = -55; x <= 55; x++)
            if (x*x*196+y*y*3025 <= 3025*196)
                ol_gfx_fill_rect(&b, 296+x, 17+y, 1, 1, ink);
    ol_gfx_draw_text(&b, 259, 13, "<       >", 1, 88, 0xffff);
    const char *legend[] = {"H/Échap Maison   Espace Pause   Entrée OK",
                            "Flèches Molette   +/- Volume   B Batterie",
                            "X Coupure   S Extinction   F Temps x20",
                            "Q Quitter"};
    for (unsigned i = 0; i < OL_ARRAY_SIZE(legend); i++)
        ol_gfx_draw_text(&b, 12, 39+16*i, legend[i], 1, b.w-20, ink);
    SDL_Texture *t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC, b.w, b.h);
    if (t && SDL_UpdateTexture(t, NULL, pixels, b.w*2)) {
        SDL_DestroyTexture(t);
        return NULL;
    }
    return t;
}

static void ol_key(ol_gui_t *g, SDL_Keycode key)
{
    switch (key) {
    case SDLK_LEFT: ol_app_handle_event(&g->app, OL_EVT_WHEEL_CCW, g->now); break;
    case SDLK_RIGHT: ol_app_handle_event(&g->app, OL_EVT_WHEEL_CW, g->now); break;
    case SDLK_PLUS: case SDLK_EQUALS: case SDLK_KP_PLUS:
        ol_app_volume_event(&g->app, g->app.volume + 5); break;
    case SDLK_MINUS: case SDLK_KP_MINUS: ol_app_volume_event(&g->app, g->app.volume - 5); break;
    case SDLK_b: ol_app_power_event(&g->app, OL_POWER_LOW_BATTERY, g->now); break;
    case SDLK_f: g->fast = !g->fast; break;
    case SDLK_x: ol_boot(g); break;
    case SDLK_s: ol_app_power_event(&g->app, OL_POWER_SHUTDOWN, g->now); g->running = false; break;
    case SDLK_q: g->running = false; break;
    default: break;
    }
}

static void ol_input(ol_gui_t *g, uint32_t tick)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) g->running = false;
        if (e.type == SDL_KEYDOWN && !e.key.repeat) ol_key(g, e.key.keysym.sym);
        if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) g->mouse = 0;
        if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
            SDL_Point p = {e.button.x, e.button.y - OL_PANEL_Y};
            for (int i = 0; i < OL_BTN_COUNT; i++)
                if (SDL_PointInRect(&p, &ol_keys[i])) g->mouse = (uint8_t)(1u << i);
            if (SDL_PointInRect(&p, &ol_wheel)) ol_key(g, p.x < 296 ? SDLK_LEFT : SDLK_RIGHT);
        }
    }
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    unsigned mask = g->mouse;
    if (keys[SDL_SCANCODE_H] || keys[SDL_SCANCODE_ESCAPE]) mask |= 1u << OL_BTN_HOME;
    if (keys[SDL_SCANCODE_SPACE]) mask |= 1u << OL_BTN_PAUSE;
    if (keys[SDL_SCANCODE_RETURN]) mask |= 1u << OL_BTN_OK;
    ol_event_t events[OL_BTN_COUNT];
    size_t n = ol_buttons_update(&g->buttons, tick, (uint8_t)mask, events, OL_BTN_COUNT);
    for (size_t i = 0; i < n; i++) ol_app_handle_event(&g->app, events[i], g->now);
}

/* Relit la texture effectivement affichée. Une ligne suffit pour ramener
 * la copie SDL à la résolution native, sans composer une seconde image. */
static bool ol_screenshot(SDL_Renderer *renderer, SDL_Texture *texture, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = SDL_RenderSetLogicalSize(renderer, 0, 0) == 0 &&
              SDL_RenderSetScale(renderer, 1, 1) == 0;
    SDL_Rect dest = {0, 0, 320, 240};
    if (ok) ok = SDL_RenderCopy(renderer, texture, NULL, &dest) == 0;
    uint16_t pixels[320];
    ol_gfx_band_t b = {pixels, 320, 0, 1};
    for (b.y0 = 0; ok && b.y0 < 240; b.y0++) {
        SDL_Rect row = {0, b.y0, 320, 1};
        ok = SDL_RenderReadPixels(renderer, &row, SDL_PIXELFORMAT_RGB565, pixels, sizeof pixels) == 0;
        if (ok) ol_ppm_band(f, &b);
    }
    ok = ok && !ferror(f);
    return fclose(f) == 0 && ok;
}

int main(int argc, char **argv)
{
    const char *root = NULL, *shot = NULL;
    long limit = -1;
    static ol_gui_t g;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--mute")) g.audio.mute = true;
        else if (!strcmp(argv[i], "--frames") && i+1 < argc) {
            char *end;
            errno = 0;
            limit = strtol(argv[++i], &end, 10);
            if (*end || limit < 1 || errno) return 2;
        } else if (!strcmp(argv[i], "--screenshot") && i+1 < argc) shot = argv[++i];
        else if (!root && argv[i][0] != '-') root = argv[i];
        else return 2;
    }
    if (!root) return 2;
    char system_dir[512];
    int n = snprintf(system_dir, sizeof system_dir, "%s/system", root);
    if (n < 0 || (size_t)n + sizeof "/progress.a" > sizeof system_dir) return 1;
    if (mkdir(system_dir, 0755) && errno != EEXIST) { perror(system_dir); return 1; }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER)) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    if (!g.audio.mute && SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fprintf(stderr, "Lecture silencieuse : %s\n", SDL_GetError());
        g.audio.mute = true;
    }
    g.audio.root = root;
    host_fs_t fs;
    file_slot_store_t slots;
    g.ports = (ol_app_ports_t){host_fs_port(&fs, root), file_slot_store_port(&slots, system_dir),
                               ol_sdl_audio_port(&g.audio)};
    ol_boot(&g);
    const int height = OL_PANEL_Y + OL_PANEL_H;
    SDL_Window *window = SDL_CreateWindow("OpenLunii", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          OL_PANEL_W*2, height*2, 0);
    SDL_Renderer *renderer = window ? SDL_CreateRenderer(window, -1, 0) : NULL;
    SDL_Texture *panel = renderer ? ol_panel(renderer) : NULL;
    if (renderer) g.screen = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, 320, 240);
    if (!panel || !g.screen || SDL_RenderSetLogicalSize(renderer, OL_PANEL_W, height)) g.failed = true;
    uint16_t pixels[320*20];
    ol_gfx_band_t band = {pixels, 320, 0, 20};
    uint32_t previous = SDL_GetTicks();
    g.running = true;
    while (g.running && !g.failed && limit != 0) {
        uint32_t tick = SDL_GetTicks();
        g.now += (tick - previous) * (g.fast ? 20u : 1u);
        previous = tick;
        ol_input(&g, tick);
        if (!g.running || g.failed) break;
        g.audio.volume = g.app.volume;
        ol_audio_event_t event;
        if (ol_sdl_audio_update(&g.audio, &event)) ol_app_audio_event(&g.app, event, g.now);
        ol_app_tick(&g.app, g.now);
        if (ol_render_frame(&g.app, &g.ports.fs, &band, ol_upload, &g, g.now) != OL_OK) g.failed = true;
        SDL_SetRenderDrawColor(renderer, 236, 156, 98, 255);
        SDL_RenderClear(renderer);
        SDL_Rect panel_rect = {0, OL_PANEL_Y, OL_PANEL_W, OL_PANEL_H};
        if (SDL_RenderCopy(renderer, g.screen, NULL, &ol_screen) ||
            SDL_RenderCopy(renderer, panel, NULL, &panel_rect)) g.failed = true;
        SDL_RenderPresent(renderer);
        if (limit > 0) limit--;
        SDL_Delay(10);
    }
    if (shot && !g.failed) g.failed = !ol_screenshot(renderer, g.screen, shot);
    g.ports.audio.stop(g.ports.audio.ctx);
    if (g.failed) fprintf(stderr, "Échec du simulateur : %s\n", SDL_GetError());
    SDL_DestroyTexture(panel);
    SDL_DestroyTexture(g.screen);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return g.failed;
}
