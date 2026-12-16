# Lunii V3 compatibility matrix

Last update: 2026-12-16. Source of truth for what OpenLunii claims about each
V3 board revision ([ADR 0014](../../decisions/0014-v3-only-active-target.md)).

Levels (each implies the previous one):

| Level | Meaning |
|---|---|
| **Documented** | the revision is known from sources (DOC / DOC-D) |
| **Compiled** | a hardware profile exists and every V3 image builds for it |
| **Tested** | images ran on a real board of this revision, evidence recorded below (date, device, log) |
| **Supported** | tested, and a non-expert can install and restore OpenLunii on it |

**No revision is tested or supported today: no OpenLunii code has run on any
device yet.**

## Board revisions (hardware profiles)

Profiles live in `firmware/boards/lunii-v3/ol_v3_profile.c`; one is chosen
explicitly with `-DOL_V3_PROFILE=<name>` (default `none`: images build but
nothing revision-dependent is driven). The straps PD3 (amplifier) and PD4
(charger) only check the choice, and must read the same with the internal
pull-up and pull-down; automatic detection is disabled until their
meaning is confirmed on real boards (`OL_V3_STRAPS_VALIDATED`).

| Profile | Amplifier (PD3) | Charger (PD4) | Seen in the field | Documented | Compiled | Tested | Supported |
|---|---|---|---|---|---|---|---|
| `v3-pam8019-mcp73833` | PAM8019 (0) | MCP73833 (0) | INC | DOC-D | yes | no | no |
| `v3-pam8019-bq25170` | PAM8019 (0) | BQ25170 (1) | INC | DOC-D | yes | no | no |
| `v3-max9792-mcp73833` | MAX9792 (1) | MCP73833 (0) | INC | DOC-D | yes, amplifier not driven | no | no |
| `v3-max9792-bq25170` | MAX9792 (1) | BQ25170 (1) | INC | DOC-D | yes, amplifier not driven | no | no |

"Seen in the field": which strap combinations exist on real boards is
unknown; the table lists the combinations the official firmware 3.1.2
handles. Revision pins PD1:PD0 (and ADC3_IN12 on PC2 on some variants) are
reported by the bring-up; their meaning is INC.

## Devices

| Device | Model evidence | Profile | Notes |
|---|---|---|---|
| `v3-a` (maintainer) | V3 very probable: ESP32-MINI-1, QSPI 25SF161B, PCB "V3.0 H0-EALUN-KMD02" (EXP); RDP not read yet | unknown: read PD3/PD4 with the bring-up | end-of-life; RAM only; destructive documented operations with explicit consent (ADR 0015) |

## Subsystems (all revisions)

| Subsystem | Code | V3 status |
|---|---|---|
| Clocks (HSI → PLL 96 MHz) | `ol_clock` | compiled; same PLL settings as the official V3 firmware (DOC-D) |
| Console UART4 PA0/PA1 | bring-up, diagnostics | compiled; pads on `v3-a` not located yet |
| Buttons, wheel PD10..PD13 | `ol_input`, `diag-input` | compiled (DOC-D) |
| Screen SPI4 + PE9/11/13/15 | `ol_lcd_ili9341`, `diag-lcd` | compiled (DOC-D); controller model HYP |
| DAC audio PA4 + DMA1 S5 + TIM6 | `ol_audio_dac`, `diag-audio` | compiled (DOC-D) |
| Amplifier PAM8019 | `ol_amp`, `ol_amp_seq` | compiled; driven only when the profile and straps agree |
| Amplifier MAX9792 | — | not implemented |
| Jack detection (analog PA6/PA7) | `ol_amp` (digital read, indicative) | adaptation pending (ADC) |
| SD card SDMMC2 (read-only) | `ol_sdmmc`, FatFs, `diag-sd`, `diag-mp3` | compiled (DOC-D) |
| USB presence PB13 | `diag-input` | compiled (DOC-D) |
| Battery, charger, power | — | not implemented |
| Watchdog (IWDG) | — | not implemented; the probe reports a hardware IWDG |
| NFC ST25DV (I2C1) | — | not implemented |
| ESP32 (SDMMC1, ESP-AT) | — | not implemented (ADR 0009) |

## Software versions seen on V3 devices

| Component | Versions known | Source | OpenLunii dependency |
|---|---|---|---|
| Lunii bootloader | 3.0 (decompiled) | DOC-D | unchanged during RAM-only development (ADR 0015) |
| Lunii main firmware | 3.1.2 (decompiled) | DOC-D | none |
| ESP32 firmware | ESP-AT on ESP-IDF v5.0-beta1, OTA partitions | DOC (R2 boot log) | the future network service will talk ESP-AT to the **official** ESP32 firmware; the AT command subset will be listed here per version |

## Recording a validation

When a subsystem or a profile is validated on a device, add a row to the
ROADMAP and here: date, device name, profile, image (commit), log excerpt
(no serial number, UID or key in the log), and change the status.
