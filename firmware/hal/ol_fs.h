/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Port "système de fichiers" : interface minimale entre la logique
 * applicative et le stockage. Implémentations prévues :
 *  - POSIX (hôte : tests, simulateur) ;
 *  - FatFs sur carte SD (cible STM32), à écrire en phase 1.
 * Les chemins utilisent '/' et sont relatifs à la racine du volume.
 */
#ifndef OL_FS_H
#define OL_FS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Rappel d'énumération : retourner false pour interrompre le parcours. */
typedef bool (*ol_fs_dir_cb)(void *user, const char *name, bool is_dir);

typedef struct ol_fs_port {
    void *ctx;
    /* Lit au plus `cap` octets du fichier. *out_len = taille lue.
     * Retourne OL_ERR_FULL si le fichier est plus grand que `cap`. */
    int (*read_file)(void *ctx, const char *path, void *buf, size_t cap, size_t *out_len);
    /* Énumère les entrées d'un répertoire (hors "." et ".."). */
    int (*list_dir)(void *ctx, const char *path, ol_fs_dir_cb cb, void *user);
    /* Lit à partir d'offset. Une lecture courte en fin de fichier réussit. */
    int (*read_at)(void *ctx, const char *path, uint32_t offset, void *buf, size_t len,
                   size_t *out_len);
} ol_fs_port_t;

#endif
