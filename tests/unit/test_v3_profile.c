/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_test.h"

#include <string.h>

#include "ol_v3_profile.h"
#include "core/ol_common.h"

#define PD(bit) (1u << (bit))

static ol_v3_straps_t straps(uint32_t idr)
{
    return (ol_v3_straps_t){.gpiod_idr = idr};
}

static void test_table_is_consistent(void)
{
    OL_CHECK(ol_v3_profile_count() == 4u);
    OL_CHECK(ol_v3_profile_at(ol_v3_profile_count()) == NULL);
    for (unsigned i = 0; i < ol_v3_profile_count(); i++) {
        const ol_v3_profile_t *p = ol_v3_profile_at(i);
        OL_CHECK(p != NULL);
        OL_CHECK(ol_v3_profile_find(p->name) == p);
        /* Only the PAM8019 has an OpenLunii amplifier sequence. */
        OL_CHECK(p->amp_supported == (p->amp == OL_V3_AMP_PAM8019));
        OL_CHECK((p->peripherals & OL_V3_HAS_ESP32) != 0);
        for (unsigned j = i + 1; j < ol_v3_profile_count(); j++) {
            const ol_v3_profile_t *q = ol_v3_profile_at(j);
            OL_CHECK(strcmp(p->name, q->name) != 0);
            OL_CHECK(p->amp != q->amp || p->charger != q->charger);
        }
    }
    OL_CHECK(ol_v3_profile_find("v2") == NULL);
    OL_CHECK(ol_v3_profile_find(NULL) == NULL);
}

static void test_suggest_follows_straps(void)
{
    const ol_v3_profile_t *p = ol_v3_profile_suggest(straps(0));
    OL_CHECK(p && p->amp == OL_V3_AMP_PAM8019 && p->charger == OL_V3_CHARGER_MCP73833);
    p = ol_v3_profile_suggest(straps(PD(3)));
    OL_CHECK(p && p->amp == OL_V3_AMP_MAX9792 && p->charger == OL_V3_CHARGER_MCP73833);
    p = ol_v3_profile_suggest(straps(PD(4)));
    OL_CHECK(p && p->amp == OL_V3_AMP_PAM8019 && p->charger == OL_V3_CHARGER_BQ25170);
    p = ol_v3_profile_suggest(straps(PD(3) | PD(4)));
    OL_CHECK(p && p->amp == OL_V3_AMP_MAX9792 && p->charger == OL_V3_CHARGER_BQ25170);
    /* Unrelated GPIOD bits (wheel PD10..PD13, revision PD0/PD1) are ignored. */
    OL_CHECK(ol_v3_profile_suggest(straps(0x3C03u)) == ol_v3_profile_suggest(straps(0)));
}

static void test_detection_disabled_until_validated(void)
{
#if OL_V3_STRAPS_VALIDATED
    OL_CHECK(ol_v3_profile_detect(straps(PD(3))) == ol_v3_profile_suggest(straps(PD(3))));
#else
    for (uint32_t idr = 0; idr < 32u; idr++) {
        OL_CHECK(ol_v3_profile_detect(straps(idr)) == NULL);
    }
#endif
}

static void test_check_full_matrix(void)
{
    /* Every profile against every strap combination: OK exactly once. */
    static const uint32_t combos[] = {0, PD(3), PD(4), PD(3) | PD(4)};
    for (unsigned i = 0; i < ol_v3_profile_count(); i++) {
        const ol_v3_profile_t *p = ol_v3_profile_at(i);
        unsigned accepted = 0;
        for (unsigned c = 0; c < 4u; c++) {
            uint32_t idr = combos[c];
            bool match = p->amp == ((idr & PD(3)) ? OL_V3_AMP_MAX9792 : OL_V3_AMP_PAM8019) &&
                         p->charger == ((idr & PD(4)) ? OL_V3_CHARGER_BQ25170 : OL_V3_CHARGER_MCP73833);
            int rc = ol_v3_profile_check(p, straps(idr));
            OL_CHECK(rc == (match ? OL_OK : OL_ERR_STATE));
            accepted += rc == OL_OK;
        }
        OL_CHECK(accepted == 1u);
    }
}

static void test_check_refuses_mismatch(void)
{
    const ol_v3_profile_t *pam = ol_v3_profile_find("v3-pam8019-mcp73833");
    OL_CHECK(pam != NULL);
    OL_CHECK(ol_v3_profile_check(pam, straps(0)) == OL_OK);
    OL_CHECK(ol_v3_profile_check(pam, straps(PD(3))) == OL_ERR_STATE);
    OL_CHECK(ol_v3_profile_check(pam, straps(PD(4))) == OL_ERR_STATE);
    OL_CHECK(ol_v3_profile_check(NULL, straps(0)) == OL_ERR_ARG);
}

static void test_revision_bits(void)
{
    OL_CHECK(ol_v3_revision_bits(straps(0)) == 0u);
    OL_CHECK(ol_v3_revision_bits(straps(PD(0))) == 1u);
    OL_CHECK(ol_v3_revision_bits(straps(PD(1))) == 2u);
    OL_CHECK(ol_v3_revision_bits(straps(PD(0) | PD(1) | PD(3) | PD(4))) == 3u);
}

int main(void)
{
    return OL_RUN(test_table_is_consistent, test_suggest_follows_straps,
                  test_detection_disabled_until_validated, test_check_full_matrix,
                  test_check_refuses_mismatch,
                  test_revision_bits);
}
