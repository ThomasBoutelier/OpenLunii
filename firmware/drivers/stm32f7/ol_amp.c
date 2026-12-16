/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_amp.c
 * @brief Amplifier driver implementation for Lunii V2.
 */
#include "ol_amp.h"

#include "bsp.h"

static ol_amp_seq_t s_amp_seq;
static ol_amp_dac_bias_fn s_dac_bias_fn;

static void apply_pins(ol_amp_pin_state_t pins)
{
    /* Always apply DAC midscale bias before asserting enable or deasserting mute. */
    if (pins.dac_midscale && s_dac_bias_fn != NULL) {
        s_dac_bias_fn();
    }
    ol_gpio_write(GPIOC, 4, pins.enable);
    ol_gpio_write(GPIOC, 5, pins.mute);
    ol_gpio_write(GPIOB, 0, pins.headphones);
}

ol_status_t ol_amp_init(ol_amp_dac_bias_fn dac_bias)
{
    s_dac_bias_fn = dac_bias;
    ol_amp_seq_init(&s_amp_seq);

    /* Configure GPIO ports and pins */
    ol_gpio_enable_port(GPIOA);
    ol_gpio_enable_port(GPIOB);
    ol_gpio_enable_port(GPIOC);

    /* Jack detect on PA7. On the V3 this line is an analog input (ADC2_IN7,
     * DOC-D): it is read passively, without internal pull, and the digital
     * level is only indicative until an ADC-based detection exists. */
    ol_gpio_input(GPIOA, 7, OL_PULL_NONE);

    /* Outputs with safe initial state: PC4=0 (off), PC5=1 (mute), PB0=0 (speaker) */
    ol_gpio_output(GPIOC, 4, false);
    ol_gpio_output(GPIOC, 5, true);
    ol_gpio_output(GPIOB, 0, false);

    /* Synchronize initial jack state */
    bool jack = ol_amp_is_jack_inserted();
    ol_amp_seq_set_jack(&s_amp_seq, jack);

    return OL_OK;
}

void ol_amp_request(bool play)
{
    ol_amp_seq_request(&s_amp_seq, play);
}

ol_amp_pin_state_t ol_amp_step(uint32_t now_ms)
{
    bool jack = ol_amp_is_jack_inserted();
    ol_amp_seq_set_jack(&s_amp_seq, jack);

    ol_amp_pin_state_t pins = ol_amp_seq_step(&s_amp_seq, now_ms);
    apply_pins(pins);
    return pins;
}

bool ol_amp_is_jack_inserted(void)
{
    return (GPIOA->IDR & (1u << 7)) != 0;
}

bool ol_amp_is_playing(void)
{
    return s_amp_seq.state == OL_AMP_STATE_PLAYING;
}

ol_amp_pin_state_t ol_amp_get_pins(void)
{
    return ol_amp_seq_get_pins(&s_amp_seq);
}
