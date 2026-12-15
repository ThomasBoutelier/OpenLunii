/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Tests du décodeur MP3 (minimp3) sur des fichiers générés par FFmpeg :
 *  - sine1k_5s_cbr64.mp3 : 1 kHz, 44,1 kHz mono, CBR 64 kbit/s, sans ID3 ni Xing
 *  - sine440_2s_id3.mp3  : 440 Hz, 22,05 kHz mono, 32 kbit/s, ID3v2 + trame Info
 */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "audio/ol_mp3.h"
#include "ol_test.h"

static FILE *g_file;
static ol_mp3_t m;
static int16_t pcm[OL_MP3_MAX_SAMPLES_PER_FRAME];

static int32_t f_read(void *ctx, uint8_t *buf, size_t len)
{
    size_t n = fread(buf, 1, len, (FILE *)ctx);
    return ferror((FILE *)ctx) ? -1 : (int32_t)n;
}
static int f_seek(void *ctx, uint32_t off) { return fseek((FILE *)ctx, (long)off, SEEK_SET); }

static int open_fixture(const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/audio/%s", OL_FIXTURES_DIR, name);
    g_file = fopen(path, "rb");
    if (!g_file) return OL_ERR_NOT_FOUND;
    ol_mp3_stream_t s = {g_file, f_read, f_seek};
    return ol_mp3_open(&m, s);
}

/* Décode tout ; retourne le nombre d'échantillons et estime la fréquence
 * dominante par comptage des passages par zéro montants, avec hystérésis
 * (le bruit de quantification près de zéro fausserait un comptage naïf). */
static uint64_t decode_all(double *freq_hz)
{
    uint64_t total = 0, crossings = 0, first = 0, last = 0;
    bool armed = false;
    int n;
    while (ol_mp3_decode(&m, pcm, &n) == OL_OK && n > 0) {
        for (int i = 0; i < n * m.channels; i += m.channels) {
            if (pcm[i] < -500) armed = true;
            if (armed && pcm[i] > 500) {
                uint64_t idx = total + (uint64_t)(i / m.channels);
                if (crossings++ == 0) first = idx;
                last = idx;
                armed = false;
            }
        }
        total += (uint64_t)n;
    }
    /* Mesure entre le premier et le dernier passage : exclut le silence de
     * délai/remplissage ajouté par l'encodeur en début et fin de fichier. */
    if (freq_hz) {
        *freq_hz = crossings > 1 ? (double)(crossings - 1) * m.sample_rate / (double)(last - first)
                                 : 0.0;
    }
    return total;
}

OL_TEST(decoder_state_fits_budget)
{
    printf("    sizeof(mp3dec_t)=%zu sizeof(ol_mp3_t)=%zu\n", ol_mp3_decoder_state_size(),
           sizeof(ol_mp3_t));
    OL_CHECK(sizeof(ol_mp3_t) < 12 * 1024);
}

OL_TEST(decode_cbr_sine)
{
    OL_CHECK_EQ_INT(open_fixture("sine1k_5s_cbr64.mp3"), OL_OK);
    OL_CHECK_EQ_INT(m.sample_rate, 44100);
    OL_CHECK_EQ_INT(m.channels, 1);
    OL_CHECK_EQ_INT(m.bitrate_kbps, 64);
    OL_CHECK_EQ_INT(m.data_start, 0);
    double f = 0;
    uint64_t total = decode_all(&f);
    /* 5 s ± une trame de délai/remplissage de l'encodeur. */
    OL_CHECK(llabs((long long)total - 5 * 44100) <= 2 * 1152);
    OL_CHECK(fabs(f - 1000.0) < 2.0);
    OL_CHECK(llabs((long long)ol_mp3_position_ms(&m) - 5000) <= 60);
    fclose(g_file);
}

OL_TEST(skips_id3_and_info_frame)
{
    OL_CHECK_EQ_INT(open_fixture("sine440_2s_id3.mp3"), OL_OK);
    OL_CHECK(m.data_start > 10); /* étiquette ID3v2 sautée */
    OL_CHECK_EQ_INT(m.sample_rate, 22050);
    double f = 0;
    uint64_t total = decode_all(&f);
    OL_CHECK(llabs((long long)total - 2 * 22050) <= 3 * 576 + 1152);
    OL_CHECK(fabs(f - 440.0) < 2.0);
    fclose(g_file);
}

OL_TEST(seek_cbr_is_accurate)
{
    OL_CHECK_EQ_INT(open_fixture("sine1k_5s_cbr64.mp3"), OL_OK);
    OL_CHECK_EQ_INT(ol_mp3_seek_ms(&m, 3000), OL_OK);
    OL_CHECK_EQ_INT(ol_mp3_position_ms(&m), 3000);
    uint64_t rest = decode_all(NULL);
    /* Il reste ~2 s (tolérance : resynchronisation + réservoir de bits). */
    OL_CHECK(llabs((long long)rest - 2 * 44100) <= 3 * 1152);
    fclose(g_file);
}

OL_TEST(rejects_non_mp3)
{
    g_file = tmpfile();
    for (int i = 0; i < 8192; i++) fputc(i * 7 & 0x55, g_file);
    rewind(g_file);
    ol_mp3_stream_t s = {g_file, f_read, f_seek};
    OL_CHECK_EQ_INT(ol_mp3_open(&m, s), OL_ERR_FORMAT);
    fclose(g_file);
}

int main(void)
{
    return OL_RUN(decoder_state_fits_budget, decode_cbr_sine, skips_id3_and_info_frame,
                  seek_cbr_is_accurate, rejects_non_mp3);
}
