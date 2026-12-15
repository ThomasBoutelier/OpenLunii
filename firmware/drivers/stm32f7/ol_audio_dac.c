/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file ol_audio_dac.c
 * @brief STM32F730 DAC audio output driver implementation.
 */
#include "ol_audio_dac.h"

#include "bsp.h"
#include "ol_clock.h"

static uint16_t s_dma_buffer[OL_AUDIO_DAC_TOTAL_BUF_SIZE] __attribute__((aligned(32)));
static ol_audio_buf_mgr_t s_buf_mgr;
static ol_audio_refill_cb_t s_refill_cb;
static void *s_refill_user;
static bool s_active;

void DMA1_Stream5_IRQHandler(void)
{
    uint32_t hisr = DMA1->HISR;

    if (hisr & DMA_HISR_HTIF5) {
        DMA1->HIFCR = DMA_HIFCR_CHTIF5;
        ol_audio_buf_on_half_transfer(&s_buf_mgr, s_refill_cb, s_refill_user);
    }

    if (hisr & DMA_HISR_TCIF5) {
        DMA1->HIFCR = DMA_HIFCR_CTCIF5;
        ol_audio_buf_on_full_transfer(&s_buf_mgr, s_refill_cb, s_refill_user);
    }

    if (hisr & (DMA_HISR_TEIF5 | DMA_HISR_DMEIF5 | DMA_HISR_FEIF5)) {
        DMA1->HIFCR = DMA_HIFCR_CTEIF5 | DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CFEIF5;
        s_buf_mgr.underruns++;
    }
}

void ol_audio_dac_set_midscale(void)
{
    /* Ensure GPIOA and DAC peripheral clocks are enabled */
    ol_gpio_analog(GPIOA, 4);

    RCC->APB1ENR |= RCC_APB1ENR_DACEN;
    (void)RCC->APB1ENR;

    /* Enable DAC channel 1 without trigger to hold constant voltage */
    DAC1->CR &= ~(DAC_CR_TEN1 | DAC_CR_DMAEN1);
    DAC1->CR |= DAC_CR_EN1;

    /* Left-aligned 12-bit midscale: 2048 << 4 = 0x8000 */
    DAC1->DHR12L1 = OL_AUDIO_DAC_MIDSCALE;
}

ol_status_t ol_audio_dac_init(uint32_t sample_rate)
{
    if (sample_rate == 0) {
        return OL_ERR_ARG;
    }

    s_active = false;
    s_refill_cb = NULL;
    s_refill_user = NULL;

    /* 1. Prime buffer with midscale silence */
    ol_audio_buf_init(&s_buf_mgr, s_dma_buffer, OL_AUDIO_DAC_HALF_BUF_SIZE);

    /* 2. Configure PA4 in analog mode and bias DAC to midscale */
    ol_audio_dac_set_midscale();

    /* 3. Configure TIM6 for TRGO update trigger at sample_rate */
    RCC->APB1ENR |= RCC_APB1ENR_TIM6EN;
    (void)RCC->APB1ENR;

    TIM6->CR1 = 0;
    TIM6->CR2 = (2u << TIM_CR2_MMS_Pos); /* MMS = 010: Update event triggers TRGO */

    uint32_t tim_clk = ol_clock_get_timclk1();
    uint32_t total_div = (tim_clk + sample_rate / 2u) / sample_rate;

    uint32_t psc;
    uint32_t arr;
    if (total_div >= 10u) {
        arr = 9u; /* period = 10 timer ticks */
        psc = (total_div + 5u) / 10u - 1u;
    } else {
        psc = 0u;
        arr = total_div > 0u ? (total_div - 1u) : 0u;
    }

    TIM6->PSC = (uint16_t)psc;
    TIM6->ARR = (uint16_t)arr;
    TIM6->EGR = TIM_EGR_UG;
    TIM6->SR = 0;

    /* 4. Configure DMA1 Stream 5 Channel 7 */
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN;
    (void)RCC->AHB1ENR;

    DMA1_Stream5->CR &= ~DMA_SxCR_EN;
    while (DMA1_Stream5->CR & DMA_SxCR_EN) {
    }

    DMA1->HIFCR = DMA_HIFCR_CTCIF5 | DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTEIF5 |
                  DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CFEIF5;

    DMA1_Stream5->PAR = (uint32_t)&(DAC1->DHR12L1);
    DMA1_Stream5->M0AR = (uint32_t)s_dma_buffer;
    DMA1_Stream5->NDTR = OL_AUDIO_DAC_TOTAL_BUF_SIZE;
    DMA1_Stream5->FCR = 0; /* Direct mode */

    /* Channel 7, Priority Very High (3), 16-bit MSIZE (1), 16-bit PSIZE (1),
     * Memory increment (MINC), Memory-to-peripheral (DIR=01), Circular mode (CIRC),
     * Half-Transfer and Transfer-Complete interrupt enable. */
    DMA1_Stream5->CR = (7u << DMA_SxCR_CHSEL_Pos) |
                       (3u << DMA_SxCR_PL_Pos) |
                       (1u << DMA_SxCR_MSIZE_Pos) |
                       (1u << DMA_SxCR_PSIZE_Pos) |
                       DMA_SxCR_MINC |
                       (1u << DMA_SxCR_DIR_Pos) |
                       DMA_SxCR_CIRC |
                       DMA_SxCR_HTIE |
                       DMA_SxCR_TCIE;

    NVIC_SetPriority(DMA1_Stream5_IRQn, 1);
    NVIC_EnableIRQ(DMA1_Stream5_IRQn);

    /* 5. Configure DAC channel 1 trigger: TSEL1 = 000 (TIM6 TRGO) */
    uint32_t cr = DAC1->CR;
    cr &= ~(DAC_CR_TSEL1 | DAC_CR_WAVE1);
    cr |= DAC_CR_TEN1 | DAC_CR_DMAEN1 | DAC_CR_EN1;
    DAC1->CR = cr;

    return OL_OK;
}

ol_status_t ol_audio_dac_start(ol_audio_refill_cb_t refill_cb, void *user)
{
    if (refill_cb == NULL) {
        return OL_ERR_ARG;
    }

    s_refill_cb = refill_cb;
    s_refill_user = user;

    /* Prime both halves with initial audio data */
    refill_cb(s_dma_buffer, OL_AUDIO_DAC_HALF_BUF_SIZE, user);
    refill_cb(s_dma_buffer + OL_AUDIO_DAC_HALF_BUF_SIZE, OL_AUDIO_DAC_HALF_BUF_SIZE, user);

    /* Reset transfer counter */
    DMA1_Stream5->NDTR = OL_AUDIO_DAC_TOTAL_BUF_SIZE;

    /* Enable DMA stream */
    DMA1_Stream5->CR |= DMA_SxCR_EN;

    /* Ensure DAC channel 1, trigger, and DMA requests are enabled */
    DAC1->CR |= DAC_CR_EN1 | DAC_CR_TEN1 | DAC_CR_DMAEN1;

    /* Start TIM6 counter to begin generating TRGO pulses */
    TIM6->CR1 |= TIM_CR1_CEN;

    s_active = true;
    return OL_OK;
}

void ol_audio_dac_stop(void)
{
    /* 1. Stop TIM6 counter */
    TIM6->CR1 &= ~TIM_CR1_CEN;

    /* 2. Disable DAC trigger and DMA */
    DAC1->CR &= ~(DAC_CR_TEN1 | DAC_CR_DMAEN1);

    /* 3. Disable DMA stream */
    DMA1_Stream5->CR &= ~DMA_SxCR_EN;
    while (DMA1_Stream5->CR & DMA_SxCR_EN) {
    }

    /* 4. Restore DAC to static midscale bias */
    DAC1->CR |= DAC_CR_EN1;
    DAC1->DHR12L1 = OL_AUDIO_DAC_MIDSCALE;

    s_active = false;
}

bool ol_audio_dac_is_active(void)
{
    return s_active;
}

const ol_audio_buf_mgr_t *ol_audio_dac_get_stats(void)
{
    return &s_buf_mgr;
}

/* --- Adapter implementing ol_audio_port_t --- */

static int ad_open(void *ctx, const char *path, uint32_t start_ms)
{
    (void)path;
    ol_audio_dac_adapter_t *ad = (ol_audio_dac_adapter_t *)ctx;
    ad->position_ms = start_ms;
    ad->playing = false;
    return OL_OK;
}

static void ad_start(void *ctx)
{
    ol_audio_dac_adapter_t *ad = (ol_audio_dac_adapter_t *)ctx;
    ad->playing = true;
}

static void ad_pause(void *ctx)
{
    ol_audio_dac_adapter_t *ad = (ol_audio_dac_adapter_t *)ctx;
    ad->playing = false;
    ol_audio_dac_stop();
}

static void ad_stop(void *ctx)
{
    ol_audio_dac_adapter_t *ad = (ol_audio_dac_adapter_t *)ctx;
    ad->playing = false;
    ol_audio_dac_stop();
}

static uint32_t ad_position(void *ctx)
{
    ol_audio_dac_adapter_t *ad = (ol_audio_dac_adapter_t *)ctx;
    return ad->position_ms;
}

ol_audio_port_t ol_audio_dac_port(ol_audio_dac_adapter_t *adapter)
{
    ol_audio_port_t port = {
        .ctx = adapter,
        .open = ad_open,
        .start = ad_start,
        .pause = ad_pause,
        .stop = ad_stop,
        .position_ms = ad_position,
    };
    return port;
}
