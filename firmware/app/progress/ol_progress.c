/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_progress.h"

#include <string.h>

#include "../core/ol_crc32.h"

/* Format de l'image (little-endian, taille fixe OL_PROGRESS_IMAGE_SIZE) :
 *   0  u32 magic "OLPG"
 *   4  u16 version
 *   6  u16 count
 *   8  u32 seq
 *  12  u32 next_stamp
 *  16  count x enregistrement { id[32] (complété par des 0), u16 chapter,
 *                               u16 réservé, u32 position_ms, u32 stamp }
 *      puis zéros jusqu'à la fin de la zone d'enregistrements
 *  N-4 u32 CRC-32 de tout ce qui précède
 */

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

size_t ol_progress_serialize(const ol_progress_t *p, uint32_t seq, uint8_t *out)
{
    memset(out, 0, OL_PROGRESS_IMAGE_SIZE);
    put32(out + 0, OL_PROGRESS_MAGIC);
    put16(out + 4, OL_PROGRESS_VERSION);
    put16(out + 6, p->count);
    put32(out + 8, seq);
    put32(out + 12, p->next_stamp);
    uint8_t *r = out + OL_PROGRESS_HEADER_SIZE;
    for (uint16_t i = 0; i < p->count; i++, r += OL_PROGRESS_RECORD_SIZE) {
        const ol_progress_entry_t *e = &p->entries[i];
        memcpy(r, e->book_id, strnlen(e->book_id, OL_BOOK_ID_MAX));
        put16(r + OL_BOOK_ID_MAX, e->chapter);
        put32(r + OL_BOOK_ID_MAX + 4, e->position_ms);
        put32(r + OL_BOOK_ID_MAX + 8, e->stamp);
    }
    uint32_t crc = ol_crc32(out, OL_PROGRESS_IMAGE_SIZE - 4);
    put32(out + OL_PROGRESS_IMAGE_SIZE - 4, crc);
    return OL_PROGRESS_IMAGE_SIZE;
}

/* Vérifie une image sans rien modifier ; retourne son numéro de séquence. */
static int image_check(const uint8_t *img, size_t len, uint32_t *seq)
{
    if (len != OL_PROGRESS_IMAGE_SIZE) return OL_ERR_FORMAT;
    if (get32(img) != OL_PROGRESS_MAGIC || get16(img + 4) != OL_PROGRESS_VERSION) {
        return OL_ERR_FORMAT;
    }
    if (ol_crc32(img, len - 4) != get32(img + len - 4)) return OL_ERR_FORMAT;
    if (get16(img + 6) > OL_PROGRESS_MAX_BOOKS) return OL_ERR_FORMAT;
    *seq = get32(img + 8);
    return OL_OK;
}

int ol_progress_deserialize(ol_progress_t *p, const uint8_t *img, size_t len, uint32_t *seq)
{
    int r = image_check(img, len, seq);
    if (r != OL_OK) return r;
    uint16_t count = get16(img + 6);
    p->count = count;
    p->next_stamp = get32(img + 12);
    const uint8_t *rec = img + OL_PROGRESS_HEADER_SIZE;
    for (uint16_t i = 0; i < count; i++, rec += OL_PROGRESS_RECORD_SIZE) {
        ol_progress_entry_t *e = &p->entries[i];
        memcpy(e->book_id, rec, OL_BOOK_ID_MAX);
        e->book_id[OL_BOOK_ID_MAX] = '\0';
        e->chapter = get16(rec + OL_BOOK_ID_MAX);
        e->position_ms = get32(rec + OL_BOOK_ID_MAX + 4);
        e->stamp = get32(rec + OL_BOOK_ID_MAX + 8);
    }
    return OL_OK;
}

int ol_progress_load(ol_progress_t *p, ol_slot_store_t store)
{
    memset(p, 0, sizeof *p);
    p->store = store;
    p->last_slot = 1; /* la première écriture ira dans l'emplacement 0 */

    /* 1er passage : trouver l'emplacement valide le plus récent. */
    int io_errors = 0;
    int best_slot = -1;
    uint32_t best_seq = 0;
    for (unsigned slot = 0; slot < 2; slot++) {
        size_t len = 0;
        uint32_t seq = 0;
        int r = store.read(store.ctx, slot, p->image, sizeof p->image, &len);
        if (r == OL_ERR_IO) io_errors++;
        if (r != OL_OK || image_check(p->image, len, &seq) != OL_OK) continue;
        /* Comparaison tolérante au débordement du compteur 32 bits. */
        if (best_slot < 0 || (int32_t)(seq - best_seq) > 0) {
            best_slot = (int)slot;
            best_seq = seq;
        }
    }
    /* 2e passage : relire et charger l'emplacement retenu. */
    if (best_slot >= 0) {
        size_t len = 0;
        uint32_t seq = 0;
        if (store.read(store.ctx, (unsigned)best_slot, p->image, sizeof p->image, &len) == OL_OK &&
            ol_progress_deserialize(p, p->image, len, &seq) == OL_OK) {
            p->seq = seq;
            p->last_slot = (unsigned)best_slot;
        } else {
            p->count = 0;
        }
    }
    return io_errors == 2 ? OL_ERR_IO : OL_OK;
}

static int find(const ol_progress_t *p, const char *id)
{
    for (uint16_t i = 0; i < p->count; i++) {
        if (strncmp(p->entries[i].book_id, id, OL_BOOK_ID_MAX) == 0) return i;
    }
    return -1;
}

const ol_progress_entry_t *ol_progress_get(const ol_progress_t *p, const char *book_id)
{
    int i = find(p, book_id);
    return i < 0 ? NULL : &p->entries[i];
}

const ol_progress_entry_t *ol_progress_last(const ol_progress_t *p)
{
    const ol_progress_entry_t *best = NULL;
    for (uint16_t i = 0; i < p->count; i++) {
        if (best == NULL || (int32_t)(p->entries[i].stamp - best->stamp) > 0) best = &p->entries[i];
    }
    return best;
}

int ol_progress_set(ol_progress_t *p, const char *book_id, uint16_t chapter, uint32_t position_ms)
{
    if (book_id == NULL || book_id[0] == '\0' || strlen(book_id) > OL_BOOK_ID_MAX) {
        return OL_ERR_ARG;
    }
    int i = find(p, book_id);
    if (i >= 0 && p->entries[i].chapter == chapter && p->entries[i].position_ms == position_ms) {
        return OL_OK; /* inchangé : pas d'écriture inutile */
    }
    if (i < 0) {
        if (p->count < OL_PROGRESS_MAX_BOOKS) {
            i = p->count++;
        } else {
            i = 0; /* éviction LRU */
            for (uint16_t k = 1; k < p->count; k++) {
                if ((int32_t)(p->entries[k].stamp - p->entries[i].stamp) < 0) i = k;
            }
        }
        memset(&p->entries[i], 0, sizeof p->entries[i]);
        ol_strlcpy(p->entries[i].book_id, book_id, sizeof p->entries[i].book_id);
    }
    p->entries[i].chapter = chapter;
    p->entries[i].position_ms = position_ms;
    p->entries[i].stamp = ++p->next_stamp;
    p->dirty = true;
    return OL_OK;
}

int ol_progress_commit(ol_progress_t *p)
{
    if (!p->dirty) return OL_OK;
    unsigned slot = p->last_slot ^ 1u;
    uint32_t seq = p->seq + 1u;
    if (seq == 0) seq = 1; /* 0 est réservé à "aucune image" */
    ol_progress_serialize(p, seq, p->image);
    int r = p->store.write(p->store.ctx, slot, p->image, OL_PROGRESS_IMAGE_SIZE);
    if (r != OL_OK) {
        /* L'emplacement visé est peut-être corrompu ; l'autre reste valide.
         * On garde `dirty` pour réessayer, et on vise le même emplacement. */
        return r;
    }
    p->seq = seq;
    p->last_slot = slot;
    p->dirty = false;
    return OL_OK;
}
