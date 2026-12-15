/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_tone.h
 * @brief Portable phase-accumulator sine generator for DAC audio output.
 *
 * Produces unsigned 12-bit samples left-aligned in uint16_t (STM32 DAC DHR12L
 * format: sample << 4), centered on mid-scale 2048 (0x8000 left-aligned).
 * Uses a fixed 256-entry const sine table with no runtime floating-point or
 * libm dependencies.
 */
#ifndef OL_TONE_H
#define OL_TONE_H

#include <stddef.h>
#include <stdint.h>

/** Mid-scale value for 12-bit DAC (0x800 = 2048). */
#define OL_TONE_MIDSCALE 2048u

/**
 * Maximum peak deviation in 12-bit LSB (safety limit for bring-up hardware).
 * Clamped to 2048 / 16 = 128.
 */
#define OL_TONE_MAX_AMPLITUDE (2048u / 16u)

/**
 * State of the tone generator.
 */
typedef struct {
    uint32_t phase;      /**< Current 32-bit phase accumulator. */
    uint32_t phase_step; /**< Phase increment per output sample. */
    uint16_t amplitude;  /**< Peak deviation in 12-bit LSB (clamped to OL_TONE_MAX_AMPLITUDE). */
} ol_tone_t;

/**
 * @brief Initialize a tone generator.
 *
 * @param t           Tone generator instance to initialize.
 * @param sample_rate Output sample rate in Hz (e.g. 16000 or 44100).
 * @param freq_hz     Desired tone frequency in Hz (e.g. 440).
 * @param amplitude   Peak deviation in 12-bit LSB. Clamped to OL_TONE_MAX_AMPLITUDE.
 */
void ol_tone_init(ol_tone_t *t, uint32_t sample_rate, uint32_t freq_hz, uint16_t amplitude);

/**
 * @brief Fill an output buffer with left-aligned 12-bit DAC samples.
 *
 * Each sample is in the range [(2048 - amplitude) << 4, (2048 + amplitude) << 4].
 * The lowest 4 bits are always 0 (STM32 DHR12L alignment).
 *
 * @param t   Tone generator instance.
 * @param buf Output buffer for n samples.
 * @param n   Number of samples to generate.
 */
void ol_tone_fill(ol_tone_t *t, uint16_t *buf, size_t n);

#endif /* OL_TONE_H */
