/* SPDX-License-Identifier: GPL-3.0-only */
#include "host_ports.h"
#include "ol_test.h"
#include "progress/ol_progress.h"

static mem_slot_store_t mem;
static ol_progress_t p;

static void fresh(void)
{
    mem_slot_store_init(&mem);
    OL_CHECK_EQ_INT(ol_progress_load(&p, mem_slot_store_port(&mem)), OL_OK);
}

/* Simule un redémarrage : l'état RAM est perdu, seul le stockage reste. */
static void reboot(void) { ol_progress_load(&p, mem_slot_store_port(&mem)); }

OL_TEST(empty_store_starts_empty)
{
    fresh();
    OL_CHECK_EQ_INT(p.count, 0);
    OL_CHECK(ol_progress_get(&p, "x") == NULL);
    OL_CHECK(ol_progress_last(&p) == NULL);
}

OL_TEST(commit_and_reload)
{
    fresh();
    ol_progress_set(&p, "livre-a", 2, 12345);
    ol_progress_set(&p, "livre-b", 0, 500);
    OL_CHECK_EQ_INT(ol_progress_commit(&p), OL_OK);
    reboot();
    const ol_progress_entry_t *e = ol_progress_get(&p, "livre-a");
    OL_CHECK(e != NULL);
    if (e) {
        OL_CHECK_EQ_INT(e->chapter, 2);
        OL_CHECK_EQ_INT(e->position_ms, 12345);
    }
    OL_CHECK_EQ_STR(ol_progress_last(&p)->book_id, "livre-b");
}

OL_TEST(slots_alternate)
{
    fresh();
    for (uint32_t i = 1; i <= 4; i++) {
        ol_progress_set(&p, "a", 0, i * 1000);
        OL_CHECK_EQ_INT(ol_progress_commit(&p), OL_OK);
        OL_CHECK_EQ_INT(p.last_slot, (i - 1) % 2);
        OL_CHECK_EQ_INT(p.seq, i);
    }
    reboot();
    OL_CHECK_EQ_INT(ol_progress_get(&p, "a")->position_ms, 4000);
}

OL_TEST(no_write_when_unchanged)
{
    fresh();
    ol_progress_set(&p, "a", 1, 1000);
    ol_progress_commit(&p);
    unsigned w = mem.writes;
    ol_progress_set(&p, "a", 1, 1000);
    ol_progress_commit(&p);
    OL_CHECK_EQ_INT(mem.writes, w);
}

OL_TEST(power_loss_during_write_keeps_previous_state)
{
    /* Coupure à chaque position possible de l'écriture : l'état relu doit
     * toujours être soit l'ancien, jamais un état corrompu. */
    for (long cut = 0; cut < (long)OL_PROGRESS_IMAGE_SIZE; cut += 7) {
        fresh();
        ol_progress_set(&p, "a", 1, 1000);
        ol_progress_commit(&p); /* seq 1, emplacement 0 */
        ol_progress_set(&p, "a", 1, 2000);
        ol_progress_commit(&p); /* seq 2, emplacement 1 */
        ol_progress_set(&p, "a", 1, 3000);
        mem.cut_after_bytes = cut;
        OL_CHECK(ol_progress_commit(&p) != OL_OK); /* vise l'emplacement 0 */
        reboot();
        const ol_progress_entry_t *e = ol_progress_get(&p, "a");
        OL_CHECK(e != NULL && e->position_ms == 2000);
        OL_CHECK_EQ_INT(p.seq, 2);
        if (ol_test_failures) {
            fprintf(stderr, "    coupure après %ld octets\n", cut);
            return;
        }
    }
}

OL_TEST(failed_commit_is_retried_and_succeeds)
{
    fresh();
    ol_progress_set(&p, "a", 0, 1);
    mem.cut_after_bytes = 10;
    OL_CHECK(ol_progress_commit(&p) != OL_OK);
    OL_CHECK(p.dirty);
    OL_CHECK_EQ_INT(ol_progress_commit(&p), OL_OK);
    reboot();
    OL_CHECK_EQ_INT(ol_progress_get(&p, "a")->position_ms, 1);
}

OL_TEST(both_slots_corrupted_starts_empty)
{
    fresh();
    ol_progress_set(&p, "a", 0, 1);
    ol_progress_commit(&p);
    ol_progress_set(&p, "a", 0, 2);
    ol_progress_commit(&p);
    mem.data[0][20] ^= 0xFF;
    mem.data[1][OL_PROGRESS_IMAGE_SIZE - 1] ^= 0x01;
    reboot();
    OL_CHECK_EQ_INT(p.count, 0);
    /* Et on peut de nouveau écrire. */
    ol_progress_set(&p, "b", 0, 7);
    OL_CHECK_EQ_INT(ol_progress_commit(&p), OL_OK);
    reboot();
    OL_CHECK_EQ_INT(ol_progress_get(&p, "b")->position_ms, 7);
}

OL_TEST(read_errors_reported)
{
    fresh();
    mem.fail_reads = true;
    OL_CHECK_EQ_INT(ol_progress_load(&p, mem_slot_store_port(&mem)), OL_ERR_IO);
}

OL_TEST(sequence_wraparound)
{
    fresh();
    ol_progress_set(&p, "a", 0, 1);
    p.seq = 0xFFFFFFFEu;
    ol_progress_commit(&p); /* seq 0xFFFFFFFF */
    ol_progress_set(&p, "a", 0, 2);
    ol_progress_commit(&p); /* seq 1 (0 réservé) */
    OL_CHECK_EQ_INT(p.seq, 1);
    reboot();
    OL_CHECK_EQ_INT(ol_progress_get(&p, "a")->position_ms, 2);
}

OL_TEST(lru_eviction_when_full)
{
    fresh();
    char id[16];
    for (int i = 0; i < OL_PROGRESS_MAX_BOOKS; i++) {
        snprintf(id, sizeof id, "b%d", i);
        ol_progress_set(&p, id, 0, (uint32_t)i);
    }
    ol_progress_set(&p, "b0", 0, 99); /* b0 redevient récent : b1 est le plus ancien */
    ol_progress_set(&p, "nouveau", 0, 1);
    OL_CHECK_EQ_INT(p.count, OL_PROGRESS_MAX_BOOKS);
    OL_CHECK(ol_progress_get(&p, "b1") == NULL);
    OL_CHECK(ol_progress_get(&p, "b0") != NULL);
    OL_CHECK(ol_progress_get(&p, "nouveau") != NULL);
}

OL_TEST(rejects_bad_ids)
{
    fresh();
    OL_CHECK_EQ_INT(ol_progress_set(&p, "", 0, 0), OL_ERR_ARG);
    OL_CHECK_EQ_INT(ol_progress_set(&p, NULL, 0, 0), OL_ERR_ARG);
    OL_CHECK_EQ_INT(ol_progress_set(&p, "0123456789012345678901234567890123", 0, 0), OL_ERR_ARG);
    /* 32 caractères exactement : accepté et relu à l'identique. */
    OL_CHECK_EQ_INT(ol_progress_set(&p, "01234567890123456789012345678901", 0, 5), OL_OK);
    ol_progress_commit(&p);
    reboot();
    OL_CHECK(ol_progress_get(&p, "01234567890123456789012345678901") != NULL);
}

int main(void)
{
    return OL_RUN(empty_store_starts_empty, commit_and_reload, slots_alternate,
                  no_write_when_unchanged, power_loss_during_write_keeps_previous_state,
                  failed_commit_is_retried_and_succeeds, both_slots_corrupted_starts_empty,
                  read_errors_reported, sequence_wraparound, lru_eviction_when_full,
                  rejects_bad_ids);
}
