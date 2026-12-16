/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_v3_profile.h"

#include <stddef.h>
#include <string.h>

#include "core/ol_common.h"

/* Every combination of the two straps documented in the official firmware.
 * Which combinations exist in the field is INC: the table lists what the
 * official firmware handles, not what has been seen. */
static const ol_v3_profile_t k_profiles[] = {
    {"v3-pam8019-mcp73833", OL_V3_AMP_PAM8019, OL_V3_CHARGER_MCP73833, true,
     OL_V3_HAS_ESP32 | OL_V3_HAS_NFC},
    {"v3-pam8019-bq25170", OL_V3_AMP_PAM8019, OL_V3_CHARGER_BQ25170, true,
     OL_V3_HAS_ESP32 | OL_V3_HAS_NFC},
    {"v3-max9792-mcp73833", OL_V3_AMP_MAX9792, OL_V3_CHARGER_MCP73833, false,
     OL_V3_HAS_ESP32 | OL_V3_HAS_NFC},
    {"v3-max9792-bq25170", OL_V3_AMP_MAX9792, OL_V3_CHARGER_BQ25170, false,
     OL_V3_HAS_ESP32 | OL_V3_HAS_NFC},
};

#define PROFILE_COUNT (sizeof(k_profiles) / sizeof(k_profiles[0]))

static unsigned strap_bit(ol_v3_straps_t straps, ol_v3_pin_t pin)
{
    return (unsigned)((straps.gpiod_idr >> pin.pin) & 1u);
}

unsigned ol_v3_profile_count(void)
{
    return (unsigned)PROFILE_COUNT;
}

const ol_v3_profile_t *ol_v3_profile_at(unsigned index)
{
    return index < PROFILE_COUNT ? &k_profiles[index] : NULL;
}

const ol_v3_profile_t *ol_v3_profile_find(const char *name)
{
    if (name == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < PROFILE_COUNT; i++) {
        if (strcmp(k_profiles[i].name, name) == 0) {
            return &k_profiles[i];
        }
    }
    return NULL;
}

const ol_v3_profile_t *ol_v3_profile_suggest(ol_v3_straps_t straps)
{
    ol_v3_amp_t amp = strap_bit(straps, OL_V3_PIN_STRAP_AMP) ? OL_V3_AMP_MAX9792 : OL_V3_AMP_PAM8019;
    ol_v3_charger_t charger =
        strap_bit(straps, OL_V3_PIN_STRAP_CHARGER) ? OL_V3_CHARGER_BQ25170 : OL_V3_CHARGER_MCP73833;
    for (size_t i = 0; i < PROFILE_COUNT; i++) {
        if (k_profiles[i].amp == amp && k_profiles[i].charger == charger) {
            return &k_profiles[i];
        }
    }
    return NULL;
}

const ol_v3_profile_t *ol_v3_profile_detect(ol_v3_straps_t straps)
{
#if OL_V3_STRAPS_VALIDATED
    return ol_v3_profile_suggest(straps);
#else
    (void)straps;
    return NULL;
#endif
}

int ol_v3_profile_check(const ol_v3_profile_t *selected, ol_v3_straps_t straps)
{
    if (selected == NULL) {
        return OL_ERR_ARG;
    }
    return ol_v3_profile_suggest(straps) == selected ? OL_OK : OL_ERR_STATE;
}

unsigned ol_v3_revision_bits(ol_v3_straps_t straps)
{
    return strap_bit(straps, OL_V3_PIN_REV0) | (strap_bit(straps, OL_V3_PIN_REV1) << 1);
}
