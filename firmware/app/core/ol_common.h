/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * OpenLunii — définitions communes à la logique applicative.
 *
 * Tout le code de firmware/app/ est indépendant du matériel : il compile
 * pour l'hôte (tests, simulateur) et pour la cible ARM sans modification.
 * Pas d'allocation dynamique : toutes les tailles sont bornées à la
 * compilation par les constantes ci-dessous.
 */
#ifndef OL_COMMON_H
#define OL_COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Codes de retour. 0 = succès, négatif = erreur. */
typedef enum {
    OL_OK = 0,
    OL_ERR_ARG = -1,         /* argument invalide */
    OL_ERR_IO = -2,          /* erreur d'entrée/sortie (SD, fichier) */
    OL_ERR_FORMAT = -3,      /* donnée mal formée (JSON, MP3, enregistrement) */
    OL_ERR_NOT_FOUND = -4,   /* fichier ou entrée absent */
    OL_ERR_FULL = -5,        /* capacité statique dépassée */
    OL_ERR_STATE = -6,       /* opération invalide dans l'état courant */
    OL_ERR_TIMEOUT = -7,     /* délai d'attente dépassé */
    OL_ERR_CRC = -8,         /* erreur de somme de contrôle / CRC */
    OL_ERR_COMM = -9,        /* erreur de communication / protocole */
    OL_ERR_BUSY = -10,       /* ressource ou carte occupée */
    OL_ERR_OVERRUN = -11,    /* dépassement de capacité de tampon / FIFO */
    OL_ERR_UNDERRUN = -12,   /* sous-régime de tampon / FIFO */
    OL_ERR_UNSUPPORTED = -13, /* fonctionnalité non supportée */
    OL_ERR_AUTH = -14        /* authentification échouée / identifiants expirés ou invalides */
} ol_status_t;

/* Limites statiques (ajustables ; impactent directement la RAM). */
#ifndef OL_BOOK_ID_MAX
#define OL_BOOK_ID_MAX 32 /* identifiant de livre, sans le '\0' */
#endif
#ifndef OL_TITLE_MAX
#define OL_TITLE_MAX 64
#endif
#ifndef OL_AUTHOR_MAX
#define OL_AUTHOR_MAX 48
#endif
#ifndef OL_CHAPTER_TITLE_MAX
#define OL_CHAPTER_TITLE_MAX 48
#endif
#ifndef OL_FILE_NAME_MAX
#define OL_FILE_NAME_MAX 16 /* noms 8.3 suffisent : "001.mp3" */
#endif
#ifndef OL_MAX_CHAPTERS
#define OL_MAX_CHAPTERS 128
#endif
#ifndef OL_LIBRARY_MAX_BOOKS
#define OL_LIBRARY_MAX_BOOKS 64
#endif
#ifndef OL_PATH_MAX
#define OL_PATH_MAX 96
#endif

#define OL_ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

/* Copie de chaîne bornée, toujours terminée par '\0'. Retourne la longueur copiée. */
size_t ol_strlcpy(char *dst, const char *src, size_t dst_size);

#endif /* OL_COMMON_H */
