/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Conversions PCM portables pour la sortie audio.
 *
 * Les Lunii V2/V3 sortent le son par le DAC 12 bits du STM32 (source :
 * symboles DAC_init / TIM6_DAC_Handler du firmware officiel, et message
 * "MP3_DECODER: DAC Underrun" en V3). Statut : confirmé par source
 * documentaire, non vérifié expérimentalement.
 */
#ifndef OL_PCM_H
#define OL_PCM_H

#include "../core/ol_common.h"

/* Gain en Q15 : 32768 = 1.0 (unité), 0 = muet. */
#define OL_GAIN_UNITY 32768u

/* Mixage stéréo entrelacé -> mono, en place possible (out == in). */
void ol_pcm_downmix_stereo(const int16_t *in, int16_t *out, size_t frames);

/* Signé 16 bits -> non signé 12 bits centré sur 2048, avec gain et
 * saturation. */
void ol_pcm_to_dac12(const int16_t *in, uint16_t *out, size_t n, uint32_t gain_q15);

#endif
