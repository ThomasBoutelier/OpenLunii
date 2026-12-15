/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_audio_dac.h
 * @brief STM32F730 DAC audio output driver with DMA circular double-buffering.
 *
 * Hardware mapping (DOC-D):
 *   DAC:  DAC1 channel 1 on PA4 in analog mode.
 *   Rate: TIM6 TRGO (update event) configured for requested sample rate (e.g. 16 kHz).
 *   DMA:  DMA1 Stream 5 Channel 7, memory-to-peripheral, 16-bit, circular mode.
 *   Data: DAC_DHR12L1 (12 bits left-aligned in uint16_t, 0x8000 = mid-scale silence).
 *
 * Cache and DMA architecture rules:
 *   - In these bring-up diagnostics, D-cache is disabled (SCB->CCR DC bit = 0), so
 *     all RAM accesses by the CPU and DMA are coherent without cache flush/invalidate.
 *   - If D-cache is enabled in future firmwares, the DMA buffer must either be placed
 *     in a non-cacheable MPU region or explicitly cleaned/invalidated (SCB_CleanDCache)
 *     around DMA half/full transfer events.
 *   - Bus matrix note (STM32F7 / RM0431): DMA1 accesses System SRAM (SRAM1 at 0x20010000+
 *     and SRAM2 at 0x2003C000+). In layouts where 0x20000000..0x2000FFFF is segregated
 *     as DTCM, DMA buffers must be linked into SRAM1/SRAM2, as DMA1 cannot master DTCM.
 *     In our contiguous RAM linker script (0x20000000-0x20040000), buffers reside in RAM.
 *
 * Interrupt handling:
 *   DMA1 Stream 5 global interrupt (DMA1_Stream5_IRQn) triggers on Half-Transfer (HT)
 *   and Transfer-Complete (TC), calling the registered refill callback to populate
 *   the inactive half-buffer.
 */
#ifndef OL_AUDIO_DAC_H
#define OL_AUDIO_DAC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ol_common.h"
#include "hw/ol_audio_buf.h"
#include "player/ol_player.h"

/** Number of samples per half-buffer (total circular buffer size = 2 * HALF_BUF_SIZE). */
#define OL_AUDIO_DAC_HALF_BUF_SIZE 512u

/** Total samples in circular buffer. */
#define OL_AUDIO_DAC_TOTAL_BUF_SIZE (2u * OL_AUDIO_DAC_HALF_BUF_SIZE)

/**
 * @brief Initialize DAC1 ch1 on PA4, TIM6, and DMA1 S5 ch7.
 *
 * Prepares peripherals and puts DAC in mid-scale bias (0x8000), but does not start
 * DMA transfer or timer.
 *
 * @param sample_rate Audio sample rate in Hz (e.g. 16000 or 44100).
 * @return OL_OK on success.
 */
ol_status_t ol_audio_dac_init(uint32_t sample_rate);

/**
 * @brief Drive DAC output to mid-scale (0x8000) immediately without DMA.
 *
 * Used by amplifier sequencer before unmute to prevent audible pops.
 */
void ol_audio_dac_set_midscale(void);

/**
 * @brief Start continuous audio streaming.
 *
 * Primes the buffer via callback and enables DMA and TIM6.
 *
 * @param refill_cb Callback invoked from DMA IRQ when a half-buffer needs new samples.
 * @param user      User context pointer passed to refill_cb.
 * @return OL_OK on success.
 */
ol_status_t ol_audio_dac_start(ol_audio_refill_cb_t refill_cb, void *user);

/**
 * @brief Stop audio streaming, disable DMA and TIM6, and park DAC at mid-scale.
 */
void ol_audio_dac_stop(void);

/**
 * @brief Check if audio playback is currently active.
 */
bool ol_audio_dac_is_active(void);

/**
 * @brief Get double-buffer statistics (refill counts, underruns).
 */
const ol_audio_buf_mgr_t *ol_audio_dac_get_stats(void);

/**
 * @brief Adapter providing the high-level ol_audio_port_t interface.
 */
typedef struct {
    uint32_t sample_rate;
    bool playing;
    uint32_t position_ms;
} ol_audio_dac_adapter_t;

/**
 * @brief Create an ol_audio_port_t instance wrapping this DAC driver.
 *
 * @param adapter Adapter state storage.
 * @return Initialized ol_audio_port_t.
 */
ol_audio_port_t ol_audio_dac_port(ol_audio_dac_adapter_t *adapter);

#endif /* OL_AUDIO_DAC_H */
