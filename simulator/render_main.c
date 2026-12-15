/* SPDX-License-Identifier: GPL-3.0-only */
#include "host_ports.h"
#include "ol_ppm.h"
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 4) {
        fprintf(stderr, "Usage : %s racine-sd library|player|chapters|settings sortie.ppm\n", argv[0]);
        return 2;
    }
    static ol_app_t app;
    host_fs_t fs;
    fake_audio_t audio;
    mem_slot_store_t slots;
    mem_slot_store_init(&slots);
    ol_app_ports_t ports = {host_fs_port(&fs, argv[1]), mem_slot_store_port(&slots), fake_audio_port(&audio)};
    if (ol_app_init(&app, &ports, 0) != OL_OK) return 1;
    if (!strcmp(argv[2], "settings")) ol_app_handle_event(&app, OL_EVT_HOME_LONG, 0);
    else if (!strcmp(argv[2], "player") || !strcmp(argv[2], "chapters")) {
        if (!app.library.count) return 1;
        ol_app_handle_event(&app, OL_EVT_OK, 0);
        if (!strcmp(argv[2], "chapters")) ol_app_handle_event(&app, OL_EVT_OK, 0);
    } else if (strcmp(argv[2], "library")) return 2;
    FILE *f = fopen(argv[3], "wb");
    if (!f) return 1;
    uint16_t pixels[320*20];
    ol_gfx_band_t band = {pixels, 320, 0, 20};
    int r = ol_render_frame(&app, &ports.fs, &band, ol_ppm_band, f, 0);
    int failed = ferror(f);
    return fclose(f) || failed || r != OL_OK;
}
