/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_mp3.h"

#include <string.h>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"

_Static_assert(sizeof(mp3dec_t) <= sizeof(((ol_mp3_t *)0)->dec_storage),
               "dec_storage trop petit pour mp3dec_t");

#define DEC(m) ((mp3dec_t *)(void *)(m)->dec_storage)

size_t ol_mp3_decoder_state_size(void) { return sizeof(mp3dec_t); }

/* Complète le tampon d'entrée. */
static int refill(ol_mp3_t *m)
{
    if (m->eof || m->in_len >= sizeof m->in) return OL_OK;
    int32_t n = m->stream.read(m->stream.ctx, m->in + m->in_len, sizeof m->in - m->in_len);
    if (n < 0) return OL_ERR_IO;
    if (n == 0) m->eof = true;
    m->in_len += (size_t)n;
    m->file_pos += (uint32_t)n;
    return OL_OK;
}

static void consume(ol_mp3_t *m, size_t n)
{
    if (n > m->in_len) n = m->in_len;
    memmove(m->in, m->in + n, m->in_len - n);
    m->in_len -= n;
}

static int reset_at(ol_mp3_t *m, uint32_t offset)
{
    if (m->stream.seek(m->stream.ctx, offset) != 0) return OL_ERR_IO;
    m->in_len = 0;
    m->eof = false;
    m->file_pos = offset;
    mp3dec_init(DEC(m));
    return refill(m);
}

int ol_mp3_open(ol_mp3_t *m, ol_mp3_stream_t stream)
{
    memset(m, 0, sizeof *m);
    m->stream = stream;
    int r = reset_at(m, 0);
    if (r != OL_OK) return r;

    /* Sauter une étiquette ID3v2 éventuelle (taille "synchsafe"). */
    if (m->in_len >= 10 && memcmp(m->in, "ID3", 3) == 0) {
        uint32_t size = ((uint32_t)(m->in[6] & 0x7F) << 21) | ((uint32_t)(m->in[7] & 0x7F) << 14) |
                        ((uint32_t)(m->in[8] & 0x7F) << 7) | (uint32_t)(m->in[9] & 0x7F);
        size += 10u + ((m->in[5] & 0x10) ? 10u : 0u); /* pied de page optionnel */
        r = reset_at(m, size);
        if (r != OL_OK) return r;
        m->data_start = size;
    }

    /* Lire l'en-tête de la première trame sans consommer. */
    /* pcm == NULL : minimp3 analyse l'en-tête sans décoder. */
    mp3dec_frame_info_t info;
    (void)mp3dec_decode_frame(DEC(m), m->in, (int)m->in_len, NULL, &info);
    if (info.frame_bytes == 0 || info.hz == 0) return OL_ERR_FORMAT;
    m->sample_rate = (uint32_t)info.hz;
    m->channels = (uint8_t)info.channels;
    m->bitrate_kbps = (uint32_t)info.bitrate_kbps;
    m->data_start += (uint32_t)info.frame_offset;
    /* Repartir du début des trames avec un décodeur neuf. */
    return reset_at(m, m->data_start);
}

int ol_mp3_decode(ol_mp3_t *m, int16_t *pcm, int *samples)
{
    *samples = 0;
    for (;;) {
        int r = refill(m);
        if (r != OL_OK) return r;
        if (m->in_len == 0) return OL_OK; /* fin */
        mp3dec_frame_info_t info;
        int n = mp3dec_decode_frame(DEC(m), m->in, (int)m->in_len, pcm, &info);
        if (info.frame_bytes == 0) {
            /* Aucune trame trouvée dans le tampon : données invalides ou fin. */
            if (m->eof) {
                m->in_len = 0;
                return OL_OK;
            }
            if (m->in_len >= sizeof m->in) consume(m, m->in_len / 2);
            continue;
        }
        consume(m, (size_t)info.frame_bytes);
        if (n > 0) {
            *samples = n;
            m->samples_played += (uint64_t)n;
            return OL_OK;
        }
        /* n == 0 : trame sautée (réservoir de bits, trame Info) -> continuer. */
    }
}

int ol_mp3_seek_ms(ol_mp3_t *m, uint32_t ms)
{
    if (m->bitrate_kbps == 0 || m->sample_rate == 0) return OL_ERR_STATE;
    /* CBR : octets = ms * kbit/s / 8. */
    uint64_t off = (uint64_t)ms * m->bitrate_kbps / 8u;
    int r = reset_at(m, m->data_start + (uint32_t)off);
    if (r != OL_OK) return r;
    m->samples_played = (uint64_t)ms * m->sample_rate / 1000u;
    return OL_OK;
}

uint32_t ol_mp3_position_ms(const ol_mp3_t *m)
{
    if (m->sample_rate == 0) return 0;
    return (uint32_t)(m->samples_played * 1000u / m->sample_rate);
}
