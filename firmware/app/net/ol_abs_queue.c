/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_abs_internal.h"
#include "core/ol_crc32.h"
#include <string.h>

ol_abs_progress_t ol_abs_merge_progress(ol_abs_progress_t local, ol_abs_progress_t remote)
{
    bool use_local = local.last_update_ms > remote.last_update_ms ||
        (local.last_update_ms == remote.last_update_ms && local.current_ms > remote.current_ms);
    ol_abs_progress_t result = use_local ? local : remote;
    result.finished = local.finished || remote.finished;
    return result;
}

uint64_t ol_abs_next_stamp(uint64_t last_local, uint64_t last_server)
{
    uint64_t latest = last_local > last_server ? last_local : last_server;
    return latest == UINT64_MAX ? latest : latest + 1;
}

/* OLQ1, sequence, clock, count, fixed-size records and trailing CRC32.
 * Integers are little endian. Padding in the C structures is never stored. */
#define OL_KEY_BYTES (OL_ABS_MAX_KEY+1)
#define OL_RECORD_BYTES (OL_KEY_BYTES+29)
#define OL_IMAGE_BYTES (17+OL_ABS_MAX_PENDING*OL_RECORD_BYTES+4)
static void ol_put(uint8_t *p, uint64_t v, unsigned bytes)
{
    for (unsigned i=0; i<bytes; ++i) { p[i]=(uint8_t)v; v >>= 8; }
}
static uint64_t ol_get(const uint8_t *p, unsigned bytes)
{
    uint64_t v = 0;
    while (bytes) v = (v<<8) | p[--bytes];
    return v;
}

static ol_status_t ol_commit(ol_abs_queue_t *q)
{
    uint8_t img[OL_IMAGE_BYTES] = {'O','L','Q','1'};
    ol_put(img+4,q->sequence+1,4);
    ol_put(img+8,q->clock_ms,8);
    img[16] = (uint8_t)q->count;
    for (unsigned i=0; i<q->count; ++i) {
        uint8_t *rec = img+17+i*OL_RECORD_BYTES;
        strcpy((char *)rec,q->entries[i].id);
        rec += OL_KEY_BYTES;
        const ol_abs_progress_t *p = &q->entries[i].value;
        ol_put(rec,p->current_ms,8);
        ol_put(rec+8,p->duration_ms,8);
        ol_put(rec+16,p->last_update_ms,8);
        ol_put(rec+24,p->progress_ppm,4);
        rec[28] = p->finished;
    }
    ol_put(img+sizeof img-4,ol_crc32(img,sizeof img-4),4);
    if (q->store.write(q->store.ctx,q->slot^1,img,sizeof img)!=OL_OK) return OL_ERR_IO;
    q->slot ^= 1;
    q->sequence++;
    return OL_OK;
}

ol_status_t ol_abs_queue_load(ol_abs_queue_t *q, ol_slot_store_t store)
{
    if (!q || !store.read || !store.write) return OL_ERR_ARG;
    memset(q,0,sizeof *q);
    q->store = store;
    q->slot = 1;
    bool found = false;
    for (unsigned slot=0; slot<2; ++slot) {
        uint8_t img[OL_IMAGE_BYTES];
        size_t n = 0;
        int rc = store.read(store.ctx,slot,img,sizeof img,&n);
        if (rc==OL_ERR_NOT_FOUND) continue;
        if (rc!=OL_OK) return OL_ERR_IO;
        if (n!=sizeof img || memcmp(img,"OLQ1",4) || img[16]>OL_ABS_MAX_PENDING ||
            ol_crc32(img,n-4)!=ol_get(img+n-4,4)) continue;
        uint32_t seq = (uint32_t)ol_get(img+4,4);
        if (found && seq-q->sequence >= UINT32_C(0x80000000)) continue;
        bool valid = true;
        for (unsigned i=0; i<img[16]; ++i) {
            const uint8_t *rec = img+17+i*OL_RECORD_BYTES;
            if (!memchr(rec,0,OL_KEY_BYTES) || !ol_abs_key_valid((const char *)rec) ||
                rec[OL_KEY_BYTES+28]>1 || ol_get(rec+OL_KEY_BYTES+24,4)>1000000)
                valid = false;
        }
        if (!valid) continue;
        found = true;
        q->count = img[16];
        q->slot = slot;
        q->sequence = seq;
        q->clock_ms = ol_get(img+8,8);
        for (unsigned i=0; i<q->count; ++i) {
            const uint8_t *rec = img+17+i*OL_RECORD_BYTES;
            strcpy(q->entries[i].id,(const char *)rec);
            rec += OL_KEY_BYTES;
            q->entries[i].value = (ol_abs_progress_t){
                .current_ms=ol_get(rec,8), .duration_ms=ol_get(rec+8,8),
                .last_update_ms=ol_get(rec+16,8), .progress_ppm=(uint32_t)ol_get(rec+24,4),
                .finished=rec[28]!=0
            };
        }
    }
    return OL_OK;
}

ol_status_t ol_abs_enqueue(ol_abs_queue_t *q, const char *key, ol_abs_progress_t value)
{
    if (!q || !q->store.write || !ol_abs_key_valid(key) || value.progress_ppm>1000000)
        return OL_ERR_ARG;
    unsigned i=0;
    while (i<q->count && strcmp(q->entries[i].id,key)) ++i;
    if (i==OL_ABS_MAX_PENDING || q->clock_ms==UINT64_MAX || value.last_update_ms==UINT64_MAX)
        return OL_ERR_FULL;
    unsigned count = q->count;
    uint64_t clock = q->clock_ms;
    ol_abs_pending_t previous = q->entries[i];
    if (i==q->count) ++q->count;
    q->clock_ms = ol_abs_next_stamp(clock,value.last_update_ms);
    value.last_update_ms = q->clock_ms;
    ol_strlcpy(q->entries[i].id,key,sizeof q->entries[i].id);
    q->entries[i].value = value;
    ol_status_t rc = ol_commit(q);
    if (rc!=OL_OK) {
        q->entries[i] = previous;
        q->count = count;
        q->clock_ms = clock;
    }
    return rc;
}

ol_status_t ol_abs_ack(ol_abs_queue_t *q, const ol_abs_pending_t *sent)
{
    if (!q || !sent || !q->store.write) return OL_ERR_ARG;
    if (!q->count || strcmp(q->entries[0].id,sent->id) ||
        q->entries[0].value.last_update_ms!=sent->value.last_update_ms) return OL_ERR_STATE;
    ol_abs_pending_t first = q->entries[0];
    --q->count;
    memmove(q->entries,q->entries+1,q->count*sizeof first);
    ol_status_t rc = ol_commit(q);
    if (rc!=OL_OK) {
        memmove(q->entries+1,q->entries,q->count*sizeof first);
        q->entries[0] = first;
        ++q->count;
    }
    return rc;
}
