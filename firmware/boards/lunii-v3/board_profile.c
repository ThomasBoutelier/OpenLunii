/* SPDX-License-Identifier: GPL-3.0-only */
/* Lunii V3: read the revision straps and check the build-time profile. */
#include <stdio.h>

#include "board.h"

/* Build-time explicit selection (CMake option OL_V3_PROFILE). */
#ifndef OL_V3_PROFILE
#error "OL_V3_PROFILE must name a profile from ol_v3_profile.c"
#endif

#define STRAP_MASK ((1u << 0) | (1u << 1) | (1u << 3) | (1u << 4))

static void straps_set_pull(ol_pull_t pull)
{
    for (unsigned pin = 0; pin < 5u; pin++) {
        if (STRAP_MASK & (1u << pin)) ol_gpio_input(GPIOD, pin, pull);
    }
}

int ol_board_profile_resolve(ol_board_profile_t *out)
{
    ol_gpio_enable_port(GPIOD);
    straps_set_pull(OL_PULL_NONE);
    ol_bsp_delay_ms(2);
    uint32_t floating = GPIOD->IDR & STRAP_MASK;
    straps_set_pull(OL_PULL_DOWN);
    ol_bsp_delay_ms(2);
    uint32_t pulled = GPIOD->IDR & STRAP_MASK;
    straps_set_pull(OL_PULL_NONE);

    out->straps.gpiod_idr = pulled;
    out->stable = floating == pulled;
    out->selected = ol_v3_profile_find(OL_V3_PROFILE);
    out->suggested = ol_v3_profile_suggest(out->straps);
    out->detected = ol_v3_profile_detect(out->straps);
    out->revision = ol_v3_revision_bits(out->straps);
    if (out->selected == NULL) return OL_ERR_ARG;
    /* Straps that change with the internal pull-down are not driven by the
     * board: their meaning cannot be trusted. */
    if (!out->stable) return OL_ERR_STATE;
    return ol_v3_profile_check(out->selected, out->straps);
}

void ol_board_profile_describe(const ol_board_profile_t *p, char *buf, size_t len)
{
    snprintf(buf, len,
             "profile: selected=%s suggested-by-straps=%s auto-detect=%s | "
             "PD3=%lu PD4=%lu REV(PD1:PD0)=%u straps-%s",
             p->selected ? p->selected->name : "INVALID",
             p->suggested ? p->suggested->name : "none",
             p->detected ? p->detected->name : "disabled (straps not validated, ADR 0014)",
             (unsigned long)((p->straps.gpiod_idr >> 3) & 1u),
             (unsigned long)((p->straps.gpiod_idr >> 4) & 1u), p->revision,
             p->stable ? "stable" : "FLOATING");
}
