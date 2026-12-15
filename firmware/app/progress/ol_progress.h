/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Persistance de la progression, résistante aux coupures d'alimentation.
 *
 * Principe (voir docs/decisions/0005-persistance-progression.md) :
 *  - deux emplacements A et B de taille fixe (sur SD : deux fichiers
 *    préalloués, réécrits sur place, sans changement de taille ni
 *    d'allocation FAT) ;
 *  - chaque écriture va dans l'emplacement le plus ancien, avec un numéro
 *    de séquence incrémenté et un CRC-32 sur l'ensemble de l'enregistrement ;
 *  - au démarrage, on retient l'emplacement valide de plus grand numéro.
 * Une écriture interrompue ne peut corrompre que l'emplacement en cours
 * d'écriture : l'autre contient toujours l'état précédent cohérent.
 */
#ifndef OL_PROGRESS_H
#define OL_PROGRESS_H

#include "../core/ol_common.h"

#ifndef OL_PROGRESS_MAX_BOOKS
#define OL_PROGRESS_MAX_BOOKS OL_LIBRARY_MAX_BOOKS
#endif

#define OL_PROGRESS_MAGIC 0x47504C4Fu /* "OLPG" en little-endian */
#define OL_PROGRESS_VERSION 1u
#define OL_PROGRESS_HEADER_SIZE 16u
#define OL_PROGRESS_RECORD_SIZE (OL_BOOK_ID_MAX + 12u)
/* Taille fixe de l'image sérialisée (en-tête + toutes les entrées + CRC). */
#define OL_PROGRESS_IMAGE_SIZE \
    (OL_PROGRESS_HEADER_SIZE + OL_PROGRESS_MAX_BOOKS * OL_PROGRESS_RECORD_SIZE + 4u)

/* Port de stockage à deux emplacements. `write` ne doit retourner OL_OK
 * qu'une fois les données durablement écrites (f_sync sur FatFs). */
typedef struct {
    void *ctx;
    int (*read)(void *ctx, unsigned slot, void *buf, size_t len, size_t *out_len);
    int (*write)(void *ctx, unsigned slot, const void *buf, size_t len);
} ol_slot_store_t;

typedef struct {
    char book_id[OL_BOOK_ID_MAX + 1];
    uint16_t chapter;
    uint32_t position_ms; /* position dans le chapitre */
    uint32_t stamp;       /* ordre d'utilisation (pour l'éviction LRU) */
} ol_progress_entry_t;

typedef struct {
    ol_slot_store_t store;
    uint32_t seq;         /* numéro de la dernière image valide (0 = aucune) */
    unsigned last_slot;   /* emplacement de cette image */
    uint32_t next_stamp;
    bool dirty;
    uint16_t count;
    ol_progress_entry_t entries[OL_PROGRESS_MAX_BOOKS];
    uint8_t image[OL_PROGRESS_IMAGE_SIZE];
} ol_progress_t;

/* Charge l'état le plus récent valide. Aucun emplacement valide n'est pas
 * une erreur : on démarre avec une progression vide. Retourne OL_ERR_IO
 * seulement si les deux lectures échouent pour une raison matérielle. */
int ol_progress_load(ol_progress_t *p, ol_slot_store_t store);

const ol_progress_entry_t *ol_progress_get(const ol_progress_t *p, const char *book_id);

/* Met à jour l'état en RAM (aucune écriture). Si la table est pleine,
 * l'entrée la moins récemment utilisée est remplacée. */
int ol_progress_set(ol_progress_t *p, const char *book_id, uint16_t chapter, uint32_t position_ms);

/* Livre le plus récemment mis à jour (pour reprendre au démarrage), ou NULL. */
const ol_progress_entry_t *ol_progress_last(const ol_progress_t *p);

/* Écrit l'état courant dans l'emplacement le plus ancien. Sans effet si
 * rien n'a changé depuis la dernière écriture réussie. */
int ol_progress_commit(ol_progress_t *p);

/* Exposé pour les tests : sérialise / valide une image. */
size_t ol_progress_serialize(const ol_progress_t *p, uint32_t seq, uint8_t *out);
int ol_progress_deserialize(ol_progress_t *p, const uint8_t *img, size_t len, uint32_t *seq);

#endif
