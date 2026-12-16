/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Lunii V3 hardware profiles: one central table describing what differs
 * between V3 board revisions (amplifier, charger, GPIO usage, peripherals).
 *
 * Portable C (no CMSIS types) so the selection logic is unit-tested on the
 * host. Board code turns ol_v3_pin_t into GPIO accesses.
 *
 * Status of every fact here: DOC-D (decompiled official firmware 3.1.2,
 * docs/hardware/gpio-matrix.md) unless stated otherwise. Nothing is EXP yet.
 *
 * Selection policy (ADR 0014): a profile is chosen EXPLICITLY at build time.
 * The strap pins read at run time are only used to CHECK the choice; they
 * never select a profile on their own while OL_V3_STRAPS_VALIDATED is 0
 * (the meaning of PD3/PD4 comes from decompilation, not measurement).
 */
#ifndef OL_V3_PROFILE_H
#define OL_V3_PROFILE_H

#include <stdbool.h>
#include <stdint.h>

/* Set to 1 only after the strap meaning is confirmed on real boards (EXP),
 * with the validation recorded in docs/hardware/lunii-v3/compatibility.md. */
#define OL_V3_STRAPS_VALIDATED 0

typedef enum {
    OL_V3_AMP_PAM8019 = 0, /* PD3 = 0: PC4 enable, PC5 mute, PB0 route */
    OL_V3_AMP_MAX9792 = 1, /* PD3 = 1: controlled through PB0/PB1 */
} ol_v3_amp_t;

typedef enum {
    OL_V3_CHARGER_MCP73833 = 0, /* PD4 = 0 */
    OL_V3_CHARGER_BQ25170 = 1,  /* PD4 = 1 */
} ol_v3_charger_t;

/* GPIO reference: port index (0 = A ... 7 = H) and pin number. */
typedef struct {
    uint8_t port;
    uint8_t pin;
} ol_v3_pin_t;

#define OL_V3_PORT_A 0u
#define OL_V3_PORT_B 1u
#define OL_V3_PORT_C 2u
#define OL_V3_PORT_D 3u

/* Peripherals present on the board (bit mask). */
#define OL_V3_HAS_ESP32 (1u << 0) /* ESP32-MINI-1 on SDMMC1, ESP-AT */
#define OL_V3_HAS_NFC (1u << 1)   /* ST25DV on I2C1 */

typedef struct {
    const char *name;
    ol_v3_amp_t amp;
    ol_v3_charger_t charger;
    /* An OpenLunii amplifier sequence exists for this amplifier. */
    bool amp_supported;
    uint32_t peripherals;
} ol_v3_profile_t;

/* Pins shared by every known V3 revision (DOC-D). */
#define OL_V3_PIN_STRAP_AMP ((ol_v3_pin_t){OL_V3_PORT_D, 3})
#define OL_V3_PIN_STRAP_CHARGER ((ol_v3_pin_t){OL_V3_PORT_D, 4})
#define OL_V3_PIN_REV0 ((ol_v3_pin_t){OL_V3_PORT_D, 0})
#define OL_V3_PIN_REV1 ((ol_v3_pin_t){OL_V3_PORT_D, 1})
#define OL_V3_PIN_USB_PRESENT ((ol_v3_pin_t){OL_V3_PORT_B, 13}) /* active high */

/* Strap readings: raw GPIOD input data register. */
typedef struct {
    uint32_t gpiod_idr;
} ol_v3_straps_t;

/* Number of profiles and access by index (for listing in diagnostics). */
unsigned ol_v3_profile_count(void);
const ol_v3_profile_t *ol_v3_profile_at(unsigned index);

/* Profile by exact name, or NULL. */
const ol_v3_profile_t *ol_v3_profile_find(const char *name);

/* Profile the straps point to (a suggestion for the operator), or NULL. */
const ol_v3_profile_t *ol_v3_profile_suggest(ol_v3_straps_t straps);

/* Automatic detection: returns the suggested profile ONLY when the strap
 * meaning has been validated (OL_V3_STRAPS_VALIDATED), NULL otherwise. */
const ol_v3_profile_t *ol_v3_profile_detect(ol_v3_straps_t straps);

/* 0 (OL_OK) when the straps agree with the explicitly selected profile;
 * OL_ERR_ARG without a profile; OL_ERR_STATE on a mismatch, in which case
 * board code must not drive the amplifier or the charger. */
int ol_v3_profile_check(const ol_v3_profile_t *selected, ol_v3_straps_t straps);

/* Revision bits PD1:PD0 (meaning unknown, INC): reported, never used. */
unsigned ol_v3_revision_bits(ol_v3_straps_t straps);

#endif
