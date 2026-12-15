/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Bibliothèque locale : inventaire des livres présents sous /audiobooks.
 * Un livre dont metadata.json est absent ou invalide est ignoré (et compté
 * dans `rejected`) sans bloquer le reste de la bibliothèque.
 */
#ifndef OL_LIBRARY_H
#define OL_LIBRARY_H

#include "../../hal/ol_fs.h"
#include "ol_book.h"

#ifndef OL_METADATA_FILE_MAX
#define OL_METADATA_FILE_MAX (16 * 1024)
#endif

typedef struct {
    ol_book_summary_t books[OL_LIBRARY_MAX_BOOKS];
    uint16_t count;
    uint16_t rejected; /* répertoires ignorés (métadonnées invalides) */
    bool truncated;    /* plus de OL_LIBRARY_MAX_BOOKS livres trouvés */
} ol_library_t;

/* Espace de travail fourni par l'appelant (évite ~25 Ko sur la pile). */
typedef struct {
    char json[OL_METADATA_FILE_MAX];
    ol_book_t book;
} ol_library_scratch_t;

/* Parcourt /audiobooks, lit chaque metadata.json et trie par titre. */
int ol_library_scan(ol_library_t *lib, const ol_fs_port_t *fs, ol_library_scratch_t *scratch);

/* Charge le livre complet (avec chapitres) d'identifiant `id`. */
int ol_library_load_book(const ol_fs_port_t *fs, const char *id, ol_library_scratch_t *scratch,
                         ol_book_t *out);

int ol_library_find(const ol_library_t *lib, const char *id); /* index ou -1 */

/* Construit "/audiobooks/<id>/<file>". Retourne OL_ERR_FULL si trop long. */
int ol_library_path(char *dst, size_t cap, const char *id, const char *file);

#endif
