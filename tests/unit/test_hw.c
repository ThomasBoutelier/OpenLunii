/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file test_hw.c
 * @brief Unit tests for portable driver helpers (ol_tone, ol_amp_seq, ol_ili9341_seq).
 */
#include "hw/ol_amp_seq.h"
#include "hw/ol_audio_buf.h"
#include "hw/ol_ili9341_seq.h"
#include "hw/ol_tone.h"
#include "ol_test.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- Tests for ol_tone --- */

OL_TEST(tone_sample_bounds_and_alignment)
{
    ol_tone_t t;
    ol_tone_init(&t, 16000, 440, OL_TONE_MAX_AMPLITUDE);

    static uint16_t samples[1000];
    ol_tone_fill(&t, samples, 1000);

    const uint16_t min_allowed = (uint16_t)((OL_TONE_MIDSCALE - OL_TONE_MAX_AMPLITUDE) << 4);
    const uint16_t max_allowed = (uint16_t)((OL_TONE_MIDSCALE + OL_TONE_MAX_AMPLITUDE) << 4);

    for (size_t i = 0; i < 1000; i++) {
        OL_CHECK(samples[i] >= min_allowed);
        OL_CHECK(samples[i] <= max_allowed);
        OL_CHECK((samples[i] & 0x000Fu) == 0);
    }
}

OL_TEST(tone_mean_over_whole_periods)
{
    ol_tone_t t;
    /* 16000 Hz, 400 Hz -> exact period of 40 samples */
    ol_tone_init(&t, 16000, 400, OL_TONE_MAX_AMPLITUDE);

    static uint16_t samples[4000]; /* 100 whole periods */
    ol_tone_fill(&t, samples, 4000);

    uint64_t sum = 0;
    for (size_t i = 0; i < 4000; i++) {
        sum += (samples[i] >> 4);
    }
    uint32_t mean = (uint32_t)(sum / 4000);

    /* Mean should be centered on 2048 (tolerance within 1 LSB) */
    OL_CHECK(mean >= 2047 && mean <= 2049);
}

OL_TEST(tone_frequency_zero_crossings_440hz)
{
    ol_tone_t t;
    ol_tone_init(&t, 16000, 440, OL_TONE_MAX_AMPLITUDE);

    static uint16_t samples[16000];
    ol_tone_fill(&t, samples, 16000);

    /* Count upward zero crossings (from < mid-scale to >= mid-scale) */
    const uint16_t midscale_shifted = (uint16_t)(OL_TONE_MIDSCALE << 4);
    int up_crossings = 0;
    for (size_t i = 1; i < 16000; i++) {
        if (samples[i - 1] < midscale_shifted && samples[i] >= midscale_shifted) {
            up_crossings++;
        }
    }

    /* 440 Hz over 1 second gives 440 cycles (tolerance ±2 Hz) */
    OL_CHECK(up_crossings >= 438 && up_crossings <= 442);
}

OL_TEST(tone_amplitude_clamping)
{
    ol_tone_t t;
    /* Pass amplitude 500 which exceeds OL_TONE_MAX_AMPLITUDE (128) */
    ol_tone_init(&t, 16000, 440, 500);
    OL_CHECK_EQ_INT(t.amplitude, OL_TONE_MAX_AMPLITUDE);

    static uint16_t samples[500];
    ol_tone_fill(&t, samples, 500);

    const uint16_t min_allowed = (uint16_t)((OL_TONE_MIDSCALE - OL_TONE_MAX_AMPLITUDE) << 4);
    const uint16_t max_allowed = (uint16_t)((OL_TONE_MIDSCALE + OL_TONE_MAX_AMPLITUDE) << 4);

    for (size_t i = 0; i < 500; i++) {
        OL_CHECK(samples[i] >= min_allowed);
        OL_CHECK(samples[i] <= max_allowed);
    }
}

OL_TEST(tone_continuity_across_fills)
{
    ol_tone_t t1;
    ol_tone_t t2;
    ol_tone_init(&t1, 16000, 440, 100);
    ol_tone_init(&t2, 16000, 440, 100);

    static uint16_t buf_part1[200];
    static uint16_t buf_part2[200];
    static uint16_t buf_full[400];

    ol_tone_fill(&t1, buf_part1, 200);
    ol_tone_fill(&t1, buf_part2, 200);

    ol_tone_fill(&t2, buf_full, 400);

    OL_CHECK(memcmp(buf_part1, buf_full, 200 * sizeof(uint16_t)) == 0);
    OL_CHECK(memcmp(buf_part2, buf_full + 200, 200 * sizeof(uint16_t)) == 0);
}

/* --- Tests for ol_amp_seq --- */

OL_TEST(amp_seq_default_state)
{
    ol_amp_seq_t seq;
    ol_amp_seq_init(&seq);

    ol_amp_pin_state_t pins = ol_amp_seq_get_pins(&seq);
    OL_CHECK(!pins.enable);
    OL_CHECK(pins.mute);
    OL_CHECK(!pins.headphones);
    OL_CHECK(!pins.dac_midscale);
}

OL_TEST(amp_seq_power_on_delay)
{
    ol_amp_seq_t seq;
    ol_amp_seq_init(&seq);

    ol_amp_seq_request(&seq, true);

    /* Step at t=100: starts ramp-up */
    ol_amp_pin_state_t pins = ol_amp_seq_step(&seq, 100);
    OL_CHECK(pins.dac_midscale);
    OL_CHECK(pins.enable);
    OL_CHECK(pins.mute);

    /* Verify never (enable=1 && mute=0) before 20 ms delay */
    for (uint32_t t = 101; t < 120; t++) {
        pins = ol_amp_seq_step(&seq, t);
        OL_CHECK(pins.enable);
        OL_CHECK(pins.mute);
        OL_CHECK(!(pins.enable && !pins.mute));
    }

    /* At t=120 (elapsed 20 ms): unmute */
    pins = ol_amp_seq_step(&seq, 120);
    OL_CHECK(pins.enable);
    OL_CHECK(!pins.mute);
}

OL_TEST(amp_seq_headphones_never_switches_while_unmuted)
{
    ol_amp_seq_t seq;
    ol_amp_seq_init(&seq);

    /* Turn on and reach unmuted playing state */
    ol_amp_seq_request(&seq, true);
    ol_amp_seq_step(&seq, 0);
    ol_amp_pin_state_t prev = ol_amp_seq_step(&seq, 20);
    OL_CHECK(prev.enable && !prev.mute && !prev.headphones);

    /* Insert headphones while playing */
    ol_amp_seq_set_jack(&seq, true);

    /* Step through transition, verifying headphones never switches while unmuted */
    for (uint32_t t = 21; t <= 60; t++) {
        ol_amp_pin_state_t cur = ol_amp_seq_step(&seq, t);
        if (cur.headphones != prev.headphones) {
            /* Headphones changed: current state must be muted */
            OL_CHECK(cur.mute);
        }
        if (!cur.mute) {
            /* While unmuted, headphones state must match intended jack */
            OL_CHECK_EQ_INT(cur.headphones, true);
        }
        prev = cur;
    }
    /* Finally unmuted with headphones selected */
    OL_CHECK(!prev.mute);
    OL_CHECK(prev.headphones);
}

OL_TEST(amp_seq_off_sequence)
{
    ol_amp_seq_t seq;
    ol_amp_seq_init(&seq);

    /* Power on to playing state */
    ol_amp_seq_request(&seq, true);
    ol_amp_seq_step(&seq, 0);
    ol_amp_seq_step(&seq, 20);

    /* Request off at t=100 */
    ol_amp_seq_request(&seq, false);
    ol_amp_pin_state_t pins = ol_amp_seq_step(&seq, 100);
    OL_CHECK(pins.mute);
    OL_CHECK(pins.enable); /* Must remain enabled while mute takes effect */

    /* For 20 ms, must remain muted and enabled */
    for (uint32_t t = 101; t < 120; t++) {
        pins = ol_amp_seq_step(&seq, t);
        OL_CHECK(pins.mute);
        OL_CHECK(pins.enable);
    }

    /* At t=120 (>= 20 ms): enable lowered to 0, mute remains 1 */
    pins = ol_amp_seq_step(&seq, 120);
    OL_CHECK(!pins.enable);
    OL_CHECK(pins.mute);
    OL_CHECK(!pins.dac_midscale);
}

OL_TEST(amp_seq_jack_change_mid_play)
{
    ol_amp_seq_t seq;
    ol_amp_seq_init(&seq);

    /* Play through speaker */
    ol_amp_seq_request(&seq, true);
    ol_amp_seq_step(&seq, 0);
    ol_amp_pin_state_t pins = ol_amp_seq_step(&seq, 20);
    OL_CHECK(pins.enable && !pins.mute && !pins.headphones);

    /* Jack inserted at t=50 */
    ol_amp_seq_set_jack(&seq, true);
    pins = ol_amp_seq_step(&seq, 50);
    OL_CHECK(pins.mute);        /* Immediate mute */
    OL_CHECK(pins.headphones);  /* Switched while muted */

    /* Remains muted for 20 ms */
    for (uint32_t t = 51; t < 70; t++) {
        pins = ol_amp_seq_step(&seq, t);
        OL_CHECK(pins.mute);
        OL_CHECK(pins.headphones);
    }

    /* Unmutes at t=70 */
    pins = ol_amp_seq_step(&seq, 70);
    OL_CHECK(!pins.mute);
    OL_CHECK(pins.headphones);

    /* Unplug jack at t=100 */
    ol_amp_seq_set_jack(&seq, false);
    pins = ol_amp_seq_step(&seq, 100);
    OL_CHECK(pins.mute);
    OL_CHECK(!pins.headphones);

    pins = ol_amp_seq_step(&seq, 120);
    OL_CHECK(!pins.mute);
    OL_CHECK(!pins.headphones);
}

/* --- Tests for ol_ili9341_seq --- */

OL_TEST(ili9341_exact_init_bytes)
{
    ol_ili9341_cmd_t cmds[8];
    size_t count = ol_ili9341_seq_init(cmds, 8);
    OL_CHECK_EQ_INT(count, 5);

    /* 1. Software reset: 0x01 (delay 120 ms) */
    OL_CHECK_EQ_INT(cmds[0].cmd, 0x01);
    OL_CHECK_EQ_INT(cmds[0].len, 0);
    OL_CHECK_EQ_INT(cmds[0].delay_ms, 120);

    /* 2. Sleep out: 0x11 (delay 120 ms) */
    OL_CHECK_EQ_INT(cmds[1].cmd, 0x11);
    OL_CHECK_EQ_INT(cmds[1].len, 0);
    OL_CHECK_EQ_INT(cmds[1].delay_ms, 120);

    /* 3. Pixel format: 0x3A = 0x55 (16 bpp) */
    OL_CHECK_EQ_INT(cmds[2].cmd, 0x3A);
    OL_CHECK_EQ_INT(cmds[2].len, 1);
    OL_CHECK_EQ_INT(cmds[2].data[0], 0x55);
    OL_CHECK_EQ_INT(cmds[2].delay_ms, 0);

    /* 4. Memory access control: 0x36 with landscape parameter (0x68) */
    OL_CHECK_EQ_INT(cmds[3].cmd, 0x36);
    OL_CHECK_EQ_INT(cmds[3].len, 1);
    OL_CHECK_EQ_INT(cmds[3].data[0], 0x68);
    OL_CHECK_EQ_INT(cmds[3].delay_ms, 0);

    /* 5. Display on: 0x29 */
    OL_CHECK_EQ_INT(cmds[4].cmd, 0x29);
    OL_CHECK_EQ_INT(cmds[4].len, 0);
    OL_CHECK_EQ_INT(cmds[4].delay_ms, 0);
}

OL_TEST(ili9341_window_band_0)
{
    ol_ili9341_cmd_t cmds[4];
    /* Window: (0, 0) to (319, 19) */
    size_t count = ol_ili9341_seq_window(cmds, 4, 0, 0, 319, 19);
    OL_CHECK_EQ_INT(count, 3);

    /* CASET 0x2A: 0x00, 0x00, 0x01, 0x3F */
    OL_CHECK_EQ_INT(cmds[0].cmd, 0x2A);
    OL_CHECK_EQ_INT(cmds[0].len, 4);
    OL_CHECK_EQ_INT(cmds[0].data[0], 0x00);
    OL_CHECK_EQ_INT(cmds[0].data[1], 0x00);
    OL_CHECK_EQ_INT(cmds[0].data[2], 0x01);
    OL_CHECK_EQ_INT(cmds[0].data[3], 0x3F);

    /* PASET 0x2B: 0x00, 0x00, 0x00, 0x13 */
    OL_CHECK_EQ_INT(cmds[1].cmd, 0x2B);
    OL_CHECK_EQ_INT(cmds[1].len, 4);
    OL_CHECK_EQ_INT(cmds[1].data[0], 0x00);
    OL_CHECK_EQ_INT(cmds[1].data[1], 0x00);
    OL_CHECK_EQ_INT(cmds[1].data[2], 0x00);
    OL_CHECK_EQ_INT(cmds[1].data[3], 0x13);

    /* RAMWR 0x2C: len 0 */
    OL_CHECK_EQ_INT(cmds[2].cmd, 0x2C);
    OL_CHECK_EQ_INT(cmds[2].len, 0);
}

OL_TEST(ili9341_window_band_last)
{
    ol_ili9341_cmd_t cmds[4];
    /* Window: (0, 220) to (319, 239) */
    size_t count = ol_ili9341_seq_window(cmds, 4, 0, 220, 319, 239);
    OL_CHECK_EQ_INT(count, 3);

    /* CASET 0x2A: 0x00, 0x00, 0x01, 0x3F */
    OL_CHECK_EQ_INT(cmds[0].cmd, 0x2A);
    OL_CHECK_EQ_INT(cmds[0].len, 4);
    OL_CHECK_EQ_INT(cmds[0].data[0], 0x00);
    OL_CHECK_EQ_INT(cmds[0].data[1], 0x00);
    OL_CHECK_EQ_INT(cmds[0].data[2], 0x01);
    OL_CHECK_EQ_INT(cmds[0].data[3], 0x3F);

    /* PASET 0x2B: 0x00, 0xDC, 0x00, 0xEF */
    OL_CHECK_EQ_INT(cmds[1].cmd, 0x2B);
    OL_CHECK_EQ_INT(cmds[1].len, 4);
    OL_CHECK_EQ_INT(cmds[1].data[0], 0x00);
    OL_CHECK_EQ_INT(cmds[1].data[1], 0xDC);
    OL_CHECK_EQ_INT(cmds[1].data[2], 0x00);
    OL_CHECK_EQ_INT(cmds[1].data[3], 0xEF);

    /* RAMWR 0x2C: len 0 */
    OL_CHECK_EQ_INT(cmds[2].cmd, 0x2C);
    OL_CHECK_EQ_INT(cmds[2].len, 0);
}

OL_TEST(ili9341_reject_out_of_range)
{
    ol_ili9341_cmd_t cmds[4];

    /* x0 > x1 */
    OL_CHECK_EQ_INT(ol_ili9341_seq_window(cmds, 4, 100, 0, 50, 10), 0);

    /* x1 >= 320 */
    OL_CHECK_EQ_INT(ol_ili9341_seq_window(cmds, 4, 0, 0, 320, 19), 0);

    /* y0 > y1 */
    OL_CHECK_EQ_INT(ol_ili9341_seq_window(cmds, 4, 0, 100, 50, 50), 0);

    /* y1 >= 240 */
    OL_CHECK_EQ_INT(ol_ili9341_seq_window(cmds, 4, 0, 0, 319, 240), 0);

    /* Buffer capacity too small */
    OL_CHECK_EQ_INT(ol_ili9341_seq_window(cmds, 2, 0, 0, 319, 19), 0);

    /* Null pointer */
    OL_CHECK_EQ_INT(ol_ili9341_seq_window(NULL, 4, 0, 0, 319, 19), 0);
}

/* --- Additional Tests for V2 Hardware Bring-Up Components --- */

OL_TEST(tone_amplitude_safety_bound_one_sixteenth)
{
    /* Requirement: amplitude bound <= 1/16 of full scale (2048 / 16 = 128) */
    OL_CHECK(OL_TONE_MAX_AMPLITUDE <= (2048u / 16u));

    ol_tone_t t;
    ol_tone_init(&t, 16000, 440, OL_TONE_MAX_AMPLITUDE);

    static uint16_t samples[2000];
    ol_tone_fill(&t, samples, 2000);

    const uint16_t min_bound = (uint16_t)((OL_TONE_MIDSCALE - (2048u / 16u)) << 4);
    const uint16_t max_bound = (uint16_t)((OL_TONE_MIDSCALE + (2048u / 16u)) << 4);

    for (size_t i = 0; i < 2000; i++) {
        OL_CHECK(samples[i] >= min_bound);
        OL_CHECK(samples[i] <= max_bound);
        OL_CHECK((samples[i] & 0x000Fu) == 0); /* 12-bit left aligned */
    }
}

static void mock_audio_refill(uint16_t *dest, size_t num_samples, void *user)
{
    uint16_t pattern = *(uint16_t *)user;
    for (size_t i = 0; i < num_samples; i++) {
        dest[i] = pattern;
    }
}

OL_TEST(buffer_refill_ping_pong_logic)
{
    #define TEST_HALF_SIZE 64u
    uint16_t buffer[2 * TEST_HALF_SIZE];
    ol_audio_buf_mgr_t mgr;

    /* Initialize and verify midscale prime */
    ol_audio_buf_init(&mgr, buffer, TEST_HALF_SIZE);
    OL_CHECK_EQ_INT(mgr.half_samples, TEST_HALF_SIZE);
    OL_CHECK_EQ_INT(mgr.refills_half0, 0);
    OL_CHECK_EQ_INT(mgr.refills_half1, 0);
    OL_CHECK_EQ_INT(mgr.underruns, 0);

    for (size_t i = 0; i < 2 * TEST_HALF_SIZE; i++) {
        OL_CHECK_EQ_INT(buffer[i], OL_AUDIO_DAC_MIDSCALE);
    }

    /* Half-transfer: refill half 0 with 0xAAAA */
    uint16_t val0 = 0xAAAAu;
    ol_audio_buf_on_half_transfer(&mgr, mock_audio_refill, &val0);
    OL_CHECK_EQ_INT(mgr.refills_half0, 1);
    OL_CHECK_EQ_INT(mgr.refills_half1, 0);

    for (size_t i = 0; i < TEST_HALF_SIZE; i++) {
        OL_CHECK_EQ_INT(buffer[i], 0xAAAAu);
    }
    for (size_t i = TEST_HALF_SIZE; i < 2 * TEST_HALF_SIZE; i++) {
        OL_CHECK_EQ_INT(buffer[i], OL_AUDIO_DAC_MIDSCALE);
    }

    /* Full-transfer: refill half 1 with 0x5555 */
    uint16_t val1 = 0x5555u;
    ol_audio_buf_on_full_transfer(&mgr, mock_audio_refill, &val1);
    OL_CHECK_EQ_INT(mgr.refills_half0, 1);
    OL_CHECK_EQ_INT(mgr.refills_half1, 1);

    for (size_t i = 0; i < TEST_HALF_SIZE; i++) {
        OL_CHECK_EQ_INT(buffer[i], 0xAAAAu);
    }
    for (size_t i = TEST_HALF_SIZE; i < 2 * TEST_HALF_SIZE; i++) {
        OL_CHECK_EQ_INT(buffer[i], 0x5555u);
    }

    /* Null callback records an underrun */
    ol_audio_buf_on_half_transfer(&mgr, NULL, NULL);
    OL_CHECK_EQ_INT(mgr.underruns, 1);
}

typedef struct {
    uint8_t bytes[1024];
    size_t byte_count;
    bool cs_active;
    bool dc_data;
    size_t cs_assertions;
    size_t cs_deassertions;
} mock_spi_t;

static void mock_spi_cmd(mock_spi_t *spi, const ol_ili9341_cmd_t *cmd)
{
    /* CS assert (active low) */
    spi->cs_active = true;
    spi->cs_assertions++;

    /* D/C low for command */
    spi->dc_data = false;
    if (spi->byte_count < sizeof(spi->bytes)) {
        spi->bytes[spi->byte_count++] = cmd->cmd;
    }

    /* D/C high for parameter bytes */
    if (cmd->len > 0) {
        spi->dc_data = true;
        for (uint8_t i = 0; i < cmd->len; i++) {
            if (spi->byte_count < sizeof(spi->bytes)) {
                spi->bytes[spi->byte_count++] = cmd->data[i];
            }
        }
    }

    /* CS deassert */
    spi->cs_active = false;
    spi->cs_deassertions++;
}

OL_TEST(ili9341_fake_spi_command_flow)
{
    mock_spi_t spi;
    memset(&spi, 0, sizeof(spi));

    ol_ili9341_cmd_t init_cmds[8];
    size_t count = ol_ili9341_seq_init(init_cmds, 8);
    OL_CHECK_EQ_INT(count, 5);

    for (size_t i = 0; i < count; i++) {
        mock_spi_cmd(&spi, &init_cmds[i]);
    }

    /* Verified CS toggled for each command */
    OL_CHECK_EQ_INT(spi.cs_assertions, 5);
    OL_CHECK_EQ_INT(spi.cs_deassertions, 5);
    OL_CHECK(!spi.cs_active);

    /* Check byte stream:
     * Cmd 0: 0x01
     * Cmd 1: 0x11
     * Cmd 2: 0x3A, 0x55
     * Cmd 3: 0x36, 0x68
     * Cmd 4: 0x29
     * Total bytes = 1 + 1 + 2 + 2 + 1 = 7 bytes */
    OL_CHECK_EQ_INT(spi.byte_count, 7);
    OL_CHECK_EQ_INT(spi.bytes[0], 0x01);
    OL_CHECK_EQ_INT(spi.bytes[1], 0x11);
    OL_CHECK_EQ_INT(spi.bytes[2], 0x3A);
    OL_CHECK_EQ_INT(spi.bytes[3], 0x55);
    OL_CHECK_EQ_INT(spi.bytes[4], 0x36);
    OL_CHECK_EQ_INT(spi.bytes[5], 0x68);
    OL_CHECK_EQ_INT(spi.bytes[6], 0x29);

    /* Window command flow for band 0 (0, 0, 319, 19) */
    mock_spi_t win_spi;
    memset(&win_spi, 0, sizeof(win_spi));

    ol_ili9341_cmd_t win_cmds[4];
    size_t win_count = ol_ili9341_seq_window(win_cmds, 4, 0, 0, 319, 19);
    OL_CHECK_EQ_INT(win_count, 3);

    for (size_t i = 0; i < win_count; i++) {
        mock_spi_cmd(&win_spi, &win_cmds[i]);
    }

    /* CASET: 0x2A, 0, 0, 1, 0x3F (5 bytes)
     * PASET: 0x2B, 0, 0, 0, 0x13 (5 bytes)
     * RAMWR: 0x2C (1 byte)
     * Total = 11 bytes */
    OL_CHECK_EQ_INT(win_spi.byte_count, 11);
    OL_CHECK_EQ_INT(win_spi.bytes[0], 0x2A);
    OL_CHECK_EQ_INT(win_spi.bytes[5], 0x2B);
    OL_CHECK_EQ_INT(win_spi.bytes[10], 0x2C);
}

OL_TEST(amp_state_machine_pop_prevention)
{
    ol_amp_seq_t seq;
    ol_amp_seq_init(&seq);

    /* Verify initial quiescent state: amp disabled, muted, no midscale */
    ol_amp_pin_state_t pins = ol_amp_seq_get_pins(&seq);
    OL_CHECK(!pins.enable);
    OL_CHECK(pins.mute);
    OL_CHECK(!pins.dac_midscale);

    /* Request play: DAC midscale must be requested immediately */
    ol_amp_seq_request(&seq, true);
    pins = ol_amp_seq_step(&seq, 0);

    /* Invariant: DAC midscale must be asserted BEFORE unmute */
    OL_CHECK(pins.dac_midscale);
    OL_CHECK(pins.enable);
    OL_CHECK(pins.mute); /* Must remain muted during 20 ms ramp */

    /* Advance time to 19 ms: still muted */
    pins = ol_amp_seq_step(&seq, 19);
    OL_CHECK(pins.dac_midscale);
    OL_CHECK(pins.enable);
    OL_CHECK(pins.mute);

    /* At 20 ms: unmute only now */
    pins = ol_amp_seq_step(&seq, 20);
    OL_CHECK(pins.dac_midscale);
    OL_CHECK(pins.enable);
    OL_CHECK(!pins.mute);

    /* Request shutdown: immediate mute while midscale remains asserted */
    ol_amp_seq_request(&seq, false);
    pins = ol_amp_seq_step(&seq, 100);
    OL_CHECK(pins.mute);
    OL_CHECK(pins.enable);
    OL_CHECK(pins.dac_midscale);

    /* After 20 ms shutdown ramp: enable and midscale lowered */
    pins = ol_amp_seq_step(&seq, 120);
    OL_CHECK(pins.mute);
    OL_CHECK(!pins.enable);
    OL_CHECK(!pins.dac_midscale);
}


int main(void)
{
    return OL_RUN(tone_sample_bounds_and_alignment,
                  tone_mean_over_whole_periods,
                  tone_frequency_zero_crossings_440hz,
                  tone_amplitude_clamping,
                  tone_continuity_across_fills,
                  tone_amplitude_safety_bound_one_sixteenth,
                  buffer_refill_ping_pong_logic,
                  ili9341_fake_spi_command_flow,
                  amp_state_machine_pop_prevention,
                  amp_seq_default_state,
                  amp_seq_power_on_delay,
                  amp_seq_headphones_never_switches_while_unmuted,
                  amp_seq_off_sequence,
                  amp_seq_jack_change_mid_play,
                  ili9341_exact_init_bytes,
                  ili9341_window_band_0,
                  ili9341_window_band_last,
                  ili9341_reject_out_of_range);
}
