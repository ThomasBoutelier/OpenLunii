/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_amp.h
 * @brief Amplifier driver for Lunii V2 (PAM8019 or MAX9792).
 *
 * Pin assignments (DOC-D):
 *   PC4: Amplifier enable (1 = active, 0 = shutdown)
 *   PC5: Amplifier mute   (1 = muted, 0 = unmuted)
 *   PB0: Output select   (0 = speaker, 1 = headphones)
 *   PA7: Headphone jack  (1 = inserted, 0 = unplugged, internal pull-up)
 *
 * Pop prevention:
 *   Reuses the verified state machine ol_amp_seq (firmware/app/hw/ol_amp_seq.h).
 *   The DAC is biased to mid-scale (2048) BEFORE the amplifier is enabled or unmuted.
 *   Power-on, power-off, and jack changes undergo a 20 ms ramp delay while muted.
 *   Safe default on reset/init is disabled (PC4=0) and muted (PC5=1).
 */
#ifndef OL_AMP_H
#define OL_AMP_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ol_common.h"
#include "hw/ol_amp_seq.h"

/** Callback type for applying DAC mid-scale bias prior to unmuting. */
typedef void (*ol_amp_dac_bias_fn)(void);

/**
 * @brief Initialize amplifier pins (PC4, PC5, PB0, PA7) and state machine.
 *
 * Safe default applied immediately: PC4=0 (disabled), PC5=1 (muted), PB0=0 (speaker).
 *
 * @param dac_bias Optional callback to drive DAC to mid-scale when required.
 * @return OL_OK on success.
 */
ol_status_t ol_amp_init(ol_amp_dac_bias_fn dac_bias);

/**
 * @brief Request amplifier power-on or shutdown.
 *
 * @param play true to request audio output, false to ramp down and power off.
 */
void ol_amp_request(bool play);

/**
 * @brief Step the amplifier state machine.
 *
 * Reads PA7 (jack detect), updates the sequencer, invokes DAC bias if needed,
 * and writes the hardware pin states (PC4, PC5, PB0).
 * Should be called periodically (e.g. in the main loop or every 1-5 ms).
 *
 * @param now_ms Current system timestamp in milliseconds (from ol_bsp_millis()).
 * @return Current pin state applied to the hardware.
 */
ol_amp_pin_state_t ol_amp_step(uint32_t now_ms);

/**
 * @brief Check if the headphone jack is physically inserted (reads PA7).
 *
 * @return true if jack is inserted (PA7 high), false otherwise.
 */
bool ol_amp_is_jack_inserted(void);

/**
 * @brief Check if amplifier has completed power-on ramp and is actively playing.
 */
bool ol_amp_is_playing(void);

/**
 * @brief Get current pin state without stepping.
 */
ol_amp_pin_state_t ol_amp_get_pins(void);

#endif /* OL_AMP_H */
