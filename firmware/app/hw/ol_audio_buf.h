/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_audio_buf.h
 * @brief Portable ping-pong double buffer refill manager for DMA audio streaming.
 *
 * Manages alternating refills of a contiguous circular DMA buffer split into
 * two equal halves:
 *   - Half 0: samples [0 .. half_samples - 1]
 *   - Half 1: samples [half_samples .. 2 * half_samples - 1]
 *
 * When DMA generates a Half-Transfer (HT) interrupt, half 0 is refilled while
 * half 1 is being transmitted.
 * When DMA generates a Transfer-Complete (TC) interrupt, half 1 is refilled while
 * half 0 is being transmitted.
 */
#ifndef OL_AUDIO_BUF_H
#define OL_AUDIO_BUF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/** Mid-scale DAC value for 12-bit left-aligned output (0x800 << 4 = 0x8000). */
#define OL_AUDIO_DAC_MIDSCALE 0x8000u

/** Callback type invoked to refill one half of the audio buffer. */
typedef void (*ol_audio_refill_cb_t)(uint16_t *dest, size_t num_samples, void *user);

/** State of the audio ping-pong buffer. */
typedef struct {
    uint16_t *buffer;           /**< Pointer to full buffer (2 * half_samples elements). */
    size_t half_samples;        /**< Number of samples per half-buffer. */
    uint32_t refills_half0;     /**< Count of completed half-0 refills. */
    uint32_t refills_half1;     /**< Count of completed half-1 refills. */
    uint32_t underruns;         /**< Count of missed refills / underruns. */
    bool pending_half0;         /**< Flag indicating half 0 needs refill. */
    bool pending_half1;         /**< Flag indicating half 1 needs refill. */
} ol_audio_buf_mgr_t;

/**
 * @brief Initialize the audio buffer manager and prime both halves with mid-scale.
 *
 * @param mgr          Manager instance.
 * @param buffer       Contiguous array of (2 * half_samples) uint16_t elements.
 * @param half_samples Number of samples in each half-buffer.
 */
static inline void ol_audio_buf_init(ol_audio_buf_mgr_t *mgr, uint16_t *buffer, size_t half_samples)
{
    mgr->buffer = buffer;
    mgr->half_samples = half_samples;
    mgr->refills_half0 = 0;
    mgr->refills_half1 = 0;
    mgr->underruns = 0;
    mgr->pending_half0 = false;
    mgr->pending_half1 = false;

    if (buffer != NULL) {
        for (size_t i = 0; i < 2u * half_samples; i++) {
            buffer[i] = OL_AUDIO_DAC_MIDSCALE;
        }
    }
}

/**
 * @brief Handle DMA Half-Transfer event (refills half 0).
 *
 * @param mgr    Manager instance.
 * @param cb     Refill callback function.
 * @param user   User pointer passed to callback.
 */
static inline void ol_audio_buf_on_half_transfer(ol_audio_buf_mgr_t *mgr,
                                                 ol_audio_refill_cb_t cb,
                                                 void *user)
{
    if (mgr->buffer != NULL && cb != NULL) {
        cb(mgr->buffer, mgr->half_samples, user);
        mgr->refills_half0++;
    } else {
        mgr->underruns++;
    }
}

/**
 * @brief Handle DMA Transfer-Complete event (refills half 1).
 *
 * @param mgr    Manager instance.
 * @param cb     Refill callback function.
 * @param user   User pointer passed to callback.
 */
static inline void ol_audio_buf_on_full_transfer(ol_audio_buf_mgr_t *mgr,
                                                 ol_audio_refill_cb_t cb,
                                                 void *user)
{
    if (mgr->buffer != NULL && cb != NULL) {
        cb(mgr->buffer + mgr->half_samples, mgr->half_samples, user);
        mgr->refills_half1++;
    } else {
        mgr->underruns++;
    }
}

/**
 * @brief Fill the entire buffer with mid-scale silence.
 */
static inline void ol_audio_buf_fill_silence(ol_audio_buf_mgr_t *mgr)
{
    if (mgr->buffer != NULL) {
        for (size_t i = 0; i < 2u * mgr->half_samples; i++) {
            mgr->buffer[i] = OL_AUDIO_DAC_MIDSCALE;
        }
    }
}

#endif /* OL_AUDIO_BUF_H */
