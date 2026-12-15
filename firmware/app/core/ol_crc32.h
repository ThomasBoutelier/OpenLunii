/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * CRC-32 IEEE 802.3 (polynôme réfléchi 0xEDB88320, init 0xFFFFFFFF,
 * XOR final 0xFFFFFFFF) — identique à zlib.crc32() en Python.
 * Utilisé pour protéger les enregistrements persistants (progression).
 */
#ifndef OL_CRC32_H
#define OL_CRC32_H

#include <stddef.h>
#include <stdint.h>

/* Calcul incrémental : crc = ol_crc32_update(0, ...) puis chaîner. */
uint32_t ol_crc32_update(uint32_t crc, const void *data, size_t len);

static inline uint32_t ol_crc32(const void *data, size_t len)
{
    return ol_crc32_update(0, data, len);
}

#endif
