/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_amp_seq.h
 * @brief Pure state machine sequencing amplifier control pins for pop-free start/stop.
 *
 * Controls:
 * - PC4: Amplifier enable (1 = enabled, 0 = shutdown).
 * - PC5: Amplifier mute (1 = muted, 0 = unmuted).
 * - PB0: Output select (0 = speaker, 1 = headphones).
 * - DAC mid-scale bias requirement (1 = DAC output must be held at 2048).
 *
 * Sequencing rules:
 * - Power-on: DAC at mid-scale -> enable=1 while mute=1 -> wait >= 20 ms -> mute=0.
 * - Power-off: mute=1 -> wait >= 20 ms -> enable=0.
 * - Output select: changes only while muted. If jack status changes during playback,
 *   mute=1, switch headphones, wait >= 20 ms, then mute=0.
 */
#ifndef OL_AMP_SEQ_H
#define OL_AMP_SEQ_H

#include <stdbool.h>
#include <stdint.h>

/** Required delay in milliseconds for pop-free amplifier state transitions. */
#define OL_AMP_RAMP_DELAY_MS 20u

/* Driver contract: when applying a pin state, the hardware driver must
 * first bring the DAC output to mid-scale (dac_midscale) and only then
 * write the enable/mute/headphones pins, so the amplifier is never enabled
 * on a DAC output that is not settled at mid-scale. */

/**
 * Desired state of the amplifier control pins and DAC bias.
 */
typedef struct {
    bool enable;       /**< PC4: 1 = amplifier enabled, 0 = shutdown. */
    bool mute;         /**< PC5: 1 = muted, 0 = unmuted. */
    bool headphones;   /**< PB0: 0 = speaker, 1 = headphones. */
    bool dac_midscale; /**< 1 = DAC must output mid-scale (2048). */
} ol_amp_pin_state_t;

/** Convenience alias for pin state. */
typedef ol_amp_pin_state_t ol_amp_pins_t;

/**
 * Internal states of the amplifier sequencer.
 */
typedef enum {
    OL_AMP_STATE_OFF = 0,
    OL_AMP_STATE_POWER_ON_WAIT,
    OL_AMP_STATE_PLAYING,
    OL_AMP_STATE_JACK_WAIT,
    OL_AMP_STATE_POWER_OFF_WAIT
} ol_amp_state_t;

/**
 * Amplifier sequencer instance.
 */
typedef struct {
    ol_amp_pin_state_t pins; /**< Current output pin state. */
    ol_amp_state_t state;    /**< Current state machine state. */
    bool request_on;         /**< External playback request (true = play, false = stop). */
    bool jack_inserted;      /**< Physical headphone jack detection state. */
    uint32_t timer_start;    /**< Millisecond timestamp when the active delay began. */
} ol_amp_seq_t;

/**
 * @brief Initialize the amplifier sequencer to default state (enable=0, mute=1).
 *
 * @param seq Sequencer instance to initialize.
 */
void ol_amp_seq_init(ol_amp_seq_t *seq);

/**
 * @brief Request amplifier power on or off.
 *
 * @param seq Sequencer instance.
 * @param on  true to request playback / power-on, false to request shutdown.
 */
void ol_amp_seq_request(ol_amp_seq_t *seq, bool on);

/**
 * @brief Update headphone jack insertion state.
 *
 * @param seq           Sequencer instance.
 * @param jack_inserted true if headphones are plugged in, false if unplugged.
 */
void ol_amp_seq_set_jack(ol_amp_seq_t *seq, bool jack_inserted);

/**
 * @brief Step the state machine given current timestamp in milliseconds.
 *
 * @param seq    Sequencer instance.
 * @param now_ms Current system time in milliseconds.
 * @return Current desired pin state.
 */
ol_amp_pin_state_t ol_amp_seq_step(ol_amp_seq_t *seq, uint32_t now_ms);

/**
 * @brief Get the current pin state without stepping.
 *
 * @param seq Sequencer instance.
 * @return Current pin state.
 */
ol_amp_pin_state_t ol_amp_seq_get_pins(const ol_amp_seq_t *seq);

#endif /* OL_AMP_SEQ_H */
