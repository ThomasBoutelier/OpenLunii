/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Modèle d'un livre audio sur la carte SD.
 *
 *   /audiobooks/<book-id>/metadata.json   (format décrit dans docs/architecture/storage-format.md)
 *   /audiobooks/<book-id>/cover.bmp
 *   /audiobooks/<book-id>/001.mp3 ...     (un fichier MP3 par chapitre)
 */
#ifndef OL_BOOK_H
#define OL_BOOK_H

#include "../core/ol_common.h"

#define OL_METADATA_FORMAT "openlunii-book"
#define OL_METADATA_VERSION 1
#define OL_AUDIOBOOKS_DIR "/audiobooks"

typedef struct {
    char title[OL_CHAPTER_TITLE_MAX];
    char file[OL_FILE_NAME_MAX];
    uint32_t duration_ms;
    uint32_t start_ms; /* calculé : somme des durées des chapitres précédents */
} ol_chapter_t;

typedef struct {
    char id[OL_BOOK_ID_MAX + 1];
    char title[OL_TITLE_MAX];
    char author[OL_AUTHOR_MAX];
    char narrator[OL_AUTHOR_MAX];
    char cover[OL_FILE_NAME_MAX];
    char abs_item_id[40]; /* identifiant Audiobookshelf, vide si absent */
    uint32_t duration_ms; /* somme des chapitres (recalculée au chargement) */
    uint16_t chapter_count;
    ol_chapter_t chapters[OL_MAX_CHAPTERS];
} ol_book_t;

/* Résumé conservé en RAM pour chaque livre de la bibliothèque. */
typedef struct {
    char id[OL_BOOK_ID_MAX + 1];
    char title[OL_TITLE_MAX];
    char author[OL_AUTHOR_MAX];
    char cover[OL_FILE_NAME_MAX];
    uint32_t duration_ms;
    uint16_t chapter_count;
} ol_book_summary_t;

/* Un identifiant valide : 1..OL_BOOK_ID_MAX caractères [a-z0-9_-]. Il sert
 * aussi de nom de répertoire, d'où l'alphabet restreint. */
bool ol_book_id_valid(const char *id);

/* Retrouve le chapitre contenant `abs_ms` (position absolue dans le livre).
 * Si abs_ms dépasse la fin, retourne le dernier chapitre et un offset borné. */
void ol_book_locate(const ol_book_t *book, uint32_t abs_ms, uint16_t *chapter, uint32_t *offset_ms);

#endif
