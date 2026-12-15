/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Lecture de metadata.json (format "openlunii-book" version 1) sans
 * allocation dynamique, à l'aide de jsmn (MIT).
 */
#ifndef OL_METADATA_H
#define OL_METADATA_H

#include "ol_book.h"

/* Analyse `json` (len octets, pas forcément terminé par '\0') vers `book`.
 * Retourne OL_OK, OL_ERR_FORMAT (JSON invalide, champ obligatoire absent,
 * format/version inconnus) ou OL_ERR_FULL (trop de chapitres/jetons). */
int ol_metadata_parse(const char *json, size_t len, ol_book_t *book);

#endif
