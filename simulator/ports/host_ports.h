/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Implémentations "desktop" des ports matériels, pour les tests et le
 * simulateur. Aucune n'est utilisée sur la cible.
 */
#ifndef OL_HOST_PORTS_H
#define OL_HOST_PORTS_H

#include "ol_fs.h"
#include "player/ol_player.h"
#include "progress/ol_progress.h"

/* ---- Système de fichiers POSIX, enraciné dans un répertoire ---------- */
typedef struct {
    char root[512];
} host_fs_t;

ol_fs_port_t host_fs_port(host_fs_t *fs, const char *root);

/* ---- Stockage à deux emplacements en mémoire, avec coupure simulée --- */
typedef struct {
    uint8_t data[2][OL_PROGRESS_IMAGE_SIZE];
    size_t len[2];
    unsigned writes;
    /* Injection de défauts : si >= 0, la prochaine écriture n'écrit que
     * `cut_after_bytes` octets puis échoue (coupure d'alimentation). */
    long cut_after_bytes;
    bool fail_reads;
} mem_slot_store_t;

void mem_slot_store_init(mem_slot_store_t *s);
ol_slot_store_t mem_slot_store_port(mem_slot_store_t *s);

/* ---- Stockage à deux emplacements dans deux fichiers ------------------ */
typedef struct {
    char path[2][512];
} file_slot_store_t;

ol_slot_store_t file_slot_store_port(file_slot_store_t *s, const char *dir);

/* ---- Audio simulé : le temps avance quand on appelle fake_audio_advance */
typedef struct {
    char path[OL_PATH_MAX];
    bool open;
    bool playing;
    uint32_t pos_ms;
    unsigned open_calls;
    int fail_open; /* code d'erreur à retourner par open(), 0 = succès */
} fake_audio_t;

ol_audio_port_t fake_audio_port(fake_audio_t *a);
/* Avance la lecture ; retourne true si la fin `duration_ms` est atteinte. */
bool fake_audio_advance(fake_audio_t *a, uint32_t ms, uint32_t duration_ms);

#endif
