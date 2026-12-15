/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Décodage MP3 en flux avec minimp3 (CC0), sans allocation dynamique.
 *
 * Le flux est lu par blocs via un rappel (FatFs f_read sur cible, fread sur
 * l'hôte). Le positionnement temporel suppose un MP3 à débit constant (CBR),
 * ce que garantit l'outil d'import (docs/decisions/0004-decodeur-mp3.md).
 *
 * Empreinte : sizeof(ol_mp3_t) ≈ 6,7 Ko (état minimp3) + tampon d'entrée.
 */
#ifndef OL_MP3_H
#define OL_MP3_H

#include "../core/ol_common.h"

#ifndef OL_MP3_INBUF_SIZE
#define OL_MP3_INBUF_SIZE 4096 /* >= 2 trames max (2 x 1441 octets) */
#endif
#define OL_MP3_MAX_SAMPLES_PER_FRAME (1152 * 2)

typedef struct {
    void *ctx;
    /* Lit jusqu'à `len` octets ; retourne le nombre lu (0 = fin), <0 = erreur. */
    int32_t (*read)(void *ctx, uint8_t *buf, size_t len);
    /* Positionne la lecture à l'octet `offset` depuis le début du fichier. */
    int (*seek)(void *ctx, uint32_t offset);
} ol_mp3_stream_t;

typedef struct {
    /* Stockage opaque de mp3dec_t (évite d'exposer minimp3.h). */
    uint32_t dec_storage[1700];
    ol_mp3_stream_t stream;
    uint8_t in[OL_MP3_INBUF_SIZE];
    size_t in_len;
    bool eof;
    uint32_t data_start;     /* octet du début des trames (après ID3v2) */
    uint32_t file_pos;       /* position fichier correspondant à in[in_len] */
    uint32_t sample_rate;
    uint8_t channels;
    uint32_t bitrate_kbps;   /* de la première trame */
    uint64_t samples_played; /* échantillons par voie depuis le début */
} ol_mp3_t;

int ol_mp3_open(ol_mp3_t *m, ol_mp3_stream_t stream);

/* Décode une trame dans `pcm` (entrelacé si stéréo). *samples = échantillons
 * par voie (0 en fin de fichier). Retourne OL_OK, OL_ERR_IO ou OL_ERR_FORMAT. */
int ol_mp3_decode(ol_mp3_t *m, int16_t *pcm, int *samples);

/* Saut à `ms` depuis le début (CBR). */
int ol_mp3_seek_ms(ol_mp3_t *m, uint32_t ms);

uint32_t ol_mp3_position_ms(const ol_mp3_t *m);

/* Taille de l'état interne du décodeur, pour vérification de dimensionnement. */
size_t ol_mp3_decoder_state_size(void);

#endif
