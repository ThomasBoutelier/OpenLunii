/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_amp_seq.c
 * @brief Amplifier pop-free pin sequencing implementation.
 */
#include "ol_amp_seq.h"
#include <stddef.h>

void ol_amp_seq_init(ol_amp_seq_t *seq)
{
    if (seq == NULL) {
        return;
    }

    seq->pins.enable = false;
    seq->pins.mute = true;
    seq->pins.headphones = false;
    seq->pins.dac_midscale = false;
    seq->state = OL_AMP_STATE_OFF;
    seq->request_on = false;
    seq->jack_inserted = false;
    seq->timer_start = 0;
}

void ol_amp_seq_request(ol_amp_seq_t *seq, bool on)
{
    if (seq != NULL) {
        seq->request_on = on;
    }
}

void ol_amp_seq_set_jack(ol_amp_seq_t *seq, bool jack_inserted)
{
    if (seq != NULL) {
        seq->jack_inserted = jack_inserted;
    }
}

ol_amp_pin_state_t ol_amp_seq_get_pins(const ol_amp_seq_t *seq)
{
    if (seq == NULL) {
        ol_amp_pin_state_t default_pins = {false, true, false, false};
        return default_pins;
    }
    return seq->pins;
}

ol_amp_pin_state_t ol_amp_seq_step(ol_amp_seq_t *seq, uint32_t now_ms)
{
    if (seq == NULL) {
        ol_amp_pin_state_t default_pins = {false, true, false, false};
        return default_pins;
    }

    switch (seq->state) {
    case OL_AMP_STATE_OFF:
        seq->pins.enable = false;
        seq->pins.mute = true;
        seq->pins.dac_midscale = false;
        seq->pins.headphones = seq->jack_inserted;

        if (seq->request_on) {
            /* Power-on order: DAC at midscale -> enable=1 while mute=1 -> wait >= 20 ms -> mute=0 */
            seq->pins.dac_midscale = true;
            seq->pins.enable = true;
            seq->pins.mute = true;
            seq->pins.headphones = seq->jack_inserted;
            seq->timer_start = now_ms;
            seq->state = OL_AMP_STATE_POWER_ON_WAIT;
        }
        break;

    case OL_AMP_STATE_POWER_ON_WAIT:
        seq->pins.dac_midscale = true;
        seq->pins.enable = true;
        seq->pins.mute = true;
        seq->pins.headphones = seq->jack_inserted;

        if (!seq->request_on) {
            seq->timer_start = now_ms;
            seq->state = OL_AMP_STATE_POWER_OFF_WAIT;
        } else if ((uint32_t)(now_ms - seq->timer_start) >= OL_AMP_RAMP_DELAY_MS) {
            seq->pins.mute = false;
            seq->state = OL_AMP_STATE_PLAYING;
        }
        break;

    case OL_AMP_STATE_PLAYING:
        seq->pins.dac_midscale = true;
        seq->pins.enable = true;

        if (!seq->request_on) {
            /* Power-off: mute=1 -> wait >= 20 ms -> enable=0 */
            seq->pins.mute = true;
            seq->timer_start = now_ms;
            seq->state = OL_AMP_STATE_POWER_OFF_WAIT;
        } else if (seq->jack_inserted != seq->pins.headphones) {
            /* Jack changed while playing: mute, switch, wait 20 ms, unmute */
            seq->pins.mute = true;
            seq->pins.headphones = seq->jack_inserted;
            seq->timer_start = now_ms;
            seq->state = OL_AMP_STATE_JACK_WAIT;
        } else {
            seq->pins.mute = false;
        }
        break;

    case OL_AMP_STATE_JACK_WAIT:
        seq->pins.dac_midscale = true;
        seq->pins.enable = true;
        seq->pins.mute = true;

        if (!seq->request_on) {
            seq->timer_start = now_ms;
            seq->state = OL_AMP_STATE_POWER_OFF_WAIT;
        } else if (seq->jack_inserted != seq->pins.headphones) {
            seq->pins.headphones = seq->jack_inserted;
            seq->timer_start = now_ms;
        } else if ((uint32_t)(now_ms - seq->timer_start) >= OL_AMP_RAMP_DELAY_MS) {
            seq->pins.mute = false;
            seq->state = OL_AMP_STATE_PLAYING;
        }
        break;

    case OL_AMP_STATE_POWER_OFF_WAIT:
        seq->pins.dac_midscale = true;
        seq->pins.enable = true;
        seq->pins.mute = true;
        seq->pins.headphones = seq->jack_inserted;

        if (seq->request_on) {
            seq->timer_start = now_ms;
            seq->state = OL_AMP_STATE_POWER_ON_WAIT;
        } else if ((uint32_t)(now_ms - seq->timer_start) >= OL_AMP_RAMP_DELAY_MS) {
            seq->pins.enable = false;
            seq->pins.mute = true;
            seq->pins.dac_midscale = false;
            seq->state = OL_AMP_STATE_OFF;
        }
        break;
    }

    return seq->pins;
}
