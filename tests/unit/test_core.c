/* SPDX-License-Identifier: GPL-3.0-only */
#include "audio/ol_pcm.h"
#include "core/ol_common.h"
#include "core/ol_crc32.h"
#include "ol_test.h"

OL_TEST(crc32_reference_vector)
{
    /* Vecteur de contrôle standard CRC-32/ISO-HDLC. */
    OL_CHECK_EQ_INT(ol_crc32("123456789", 9), 0xCBF43926u);
    OL_CHECK_EQ_INT(ol_crc32("", 0), 0);
}

OL_TEST(crc32_incremental_equals_oneshot)
{
    const char *s = "OpenLunii progression";
    uint32_t a = ol_crc32(s, strlen(s));
    uint32_t b = ol_crc32_update(ol_crc32_update(0, s, 5), s + 5, strlen(s) - 5);
    OL_CHECK_EQ_INT(a, b);
}

OL_TEST(strlcpy_truncates_and_terminates)
{
    char buf[4];
    OL_CHECK_EQ_INT(ol_strlcpy(buf, "abcdef", sizeof buf), 3);
    OL_CHECK_EQ_STR(buf, "abc");
    OL_CHECK_EQ_INT(ol_strlcpy(buf, NULL, sizeof buf), 0);
    OL_CHECK_EQ_STR(buf, "");
}

OL_TEST(pcm_dac12_mapping)
{
    int16_t in[5] = {-32768, -1, 0, 16384, 32767};
    uint16_t out[5];
    ol_pcm_to_dac12(in, out, 5, OL_GAIN_UNITY);
    OL_CHECK_EQ_INT(out[0], 0);
    OL_CHECK_EQ_INT(out[2], 2048);
    OL_CHECK_EQ_INT(out[3], 3072);
    OL_CHECK_EQ_INT(out[4], 4095);
    for (int i = 0; i < 5; i++) OL_CHECK(out[i] <= 4095);
}

OL_TEST(pcm_gain_and_saturation)
{
    int16_t in[2] = {32767, -32768};
    uint16_t out[2];
    ol_pcm_to_dac12(in, out, 2, 0);
    OL_CHECK_EQ_INT(out[0], 2048); /* muet = point milieu, pas de "clic" */
    OL_CHECK_EQ_INT(out[1], 2048);
    ol_pcm_to_dac12(in, out, 2, 2 * OL_GAIN_UNITY); /* gain x2 : saturation */
    OL_CHECK_EQ_INT(out[0], 4095);
    OL_CHECK_EQ_INT(out[1], 0);
}

OL_TEST(pcm_downmix)
{
    int16_t st[4] = {100, 300, -200, 200};
    int16_t mono[2];
    ol_pcm_downmix_stereo(st, mono, 2);
    OL_CHECK_EQ_INT(mono[0], 200);
    OL_CHECK_EQ_INT(mono[1], 0);
}

int main(void)
{
    return OL_RUN(crc32_reference_vector, crc32_incremental_equals_oneshot,
                  strlcpy_truncates_and_terminates, pcm_dac12_mapping, pcm_gain_and_saturation,
                  pcm_downmix);
}
