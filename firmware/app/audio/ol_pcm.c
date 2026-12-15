/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_pcm.h"

void ol_pcm_downmix_stereo(const int16_t *in, int16_t *out, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        int32_t s = ((int32_t)in[2 * i] + (int32_t)in[2 * i + 1]) / 2;
        out[i] = (int16_t)s;
    }
}

void ol_pcm_to_dac12(const int16_t *in, uint16_t *out, size_t n, uint32_t gain_q15)
{
    for (size_t i = 0; i < n; i++) {
        int32_t s = (int32_t)(((int64_t)in[i] * (int64_t)gain_q15) >> 15);
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        out[i] = (uint16_t)((s + 32768) >> 4);
    }
}
