# Installation feasibility study — Lunii V3

Updated 2026-12-16 following [X1–X8](experiments-v3.md) and the
[independent binary review](independent-boot-audit-v3.md).

Question: **can a general-public user install OpenLunii on a Lunii V3
without opening it and without an external programmer?** This is an
interoperability study of documented and observable interfaces, not
vulnerability research: no exploit, no bypass of cryptographic checks
(permanent rules, AGENTS.md and ADR 0015). Installations that wipe the
device completely and irreversibly are in scope.

Statuses (docs/hardware/README.md): **DOC** public documentation or
published community analysis; **DOC-D** our reading of the decompiled
official firmware; **EXP** observed on our own device; **HYP** hypothesis;
**INC** unknown. "R2" = the community analysis Lunii_v3.RE (ANALYSIS_v3.md,
HARDWARE_v3.md, CIPHERING_v3.md); "QT" = the Lunii.QT application source;
"Notice" = the official V3 user manual ("Ma Fabrique à Histoires", modèle 3).

## 1. Requirements (scope)

Required: no opening of the device, no external programmer (no SWD probe,
no BOOT0 strap, no soldering), a procedure a non-expert can follow.

**Not required any more** (decision of the maintainer, 2026-12-16): keeping
the official firmware, the user data, the manufacturer's device-specific
data, the official bootloader, or the possibility to go back to the Lunii
system. A manufacturer procedure that unlocks the device **with a full
erase** therefore meets the requirements.

Permanent project rules (ADR 0015): no exploit, no bypass of a signature or
encryption check, no search for the manufacturer's private keys, no
publication of keys or device identifiers, no irreversible protection
(RDP 2, ESP32 eFuses), no destructive operation triggered by a tool;
documented destructive operations (including the RDP 1 → 0 regression
documented by ST) are allowed on our devices with the maintainer's
explicit consent. Restrictions of this phase (AGENTS.md): no TLS
interception, no use of the factory test mode.

## 2. Conclusion

**In the sources studied and on the interfaces observed, we found no
documented method that runs third-party firmware on a Lunii V3 without
opening it.** This is the absence of an identified method, **not a proof of
technical impossibility**:

- What we know (DOC, R2, firmware 3.1.2/3.1.3): every official path that
  writes the main firmware (`fa.bin` on the storage, backup image) ends in
  the bootloader's SHA-256 + ECDSA signature check, with a key held by the
  manufacturer. The relaxed requirements do not change this: accepting the
  loss of data does not give access to a path that skips the signature.
- What we observed (EXP, firmware 3.1.5): over USB the device exposes one
  USB mass-storage interface and nothing else (no DFU, serial, HID or
  vendor interface); see §4.
- What the manufacturer documents for users (DOC, Notice): updates arrive
  over Wi-Fi during synchronisation; the USB socket is documented for
  charging. The [Lunii-3 reset FAQ](https://support.lunii.com/hc/fr/articles/360002372418-Comment-r%C3%A9initialiser-Ma-Fabrique-%C3%A0-Histoires)
  (DOC, 18 February 2026) explicitly includes firmware reinstallation,
  deletion of stories and saved networks, settings reset and account
  dissociation. Which image is selected, whether it is fetched, and
  whether the bootloader changes are INC. Do not test this on v3-a.
- An erase alone does not provision persistent startup. Access to ST's
  loader, available transports on this exact part, external routing and
  a supported owner handoff remain separate questions (audit §8).
- No owner developer mode or end-of-life release procedure was found in
  the reviewed [settings](https://support.lunii.com/hc/fr/articles/10793786354461-Comment-acc%C3%A9der-au-menu-Param%C3%A8tres-sur-Ma-Fabrique-%C3%A0-Histoires-mod%C3%A8le-Lunii-3)
  and reset instructions. An after-sales repair service alone establishes
  no user programming right. No vendor contact or reset was attempted.

What would change the conclusion: a manufacturer unlock or signing
procedure (questions §7), a documented maintenance mode, or new public
analyses of firmware ≥ 3.1.5. What remains useful without them: content
management and Wi-Fi configuration by independent software (already done
by QT), and OpenLunii development on opened devices.

### Exact limits of what was studied

- Internals come from community analyses of bootloader v3.0 and firmware
  3.1.2/3.1.3; the device observed runs **3.1.5** (EXP), not analysed.
  Behaviour may have changed.
- Observed: the USB normal mode (device switched on, main firmware), cached
  USB descriptors, read-only storage, charging while off and startup
  with USB (X5–X6). **Not observed yet**: backup firmware mode, the BOS
  descriptor (not read, to avoid opening the device handle), Wi-Fi, the
  ESP32, the mobile application.
- Not studied: the mobile application internals, the manufacturer backend
  beyond what R2 documents, or private service procedures.
- One device observed so far.

## 3. Interface map

Capabilities: C = communication, F = file transfer, Cfg = configuration,
U = official update, R = recovery, P = third-party programming authorised
by the manufacturer.

| Interface | Physical access | C | F | Cfg | U | R | P | Evidence |
|---|---|---|---|---|---|---|---|---|
| USB-C, mass storage (STM32 OTG HS, PB14/PB15) | external | yes | yes: content, `.md`, `.pi`, `fa.bin` | via files (`.cfg`, `.bgt`, `cmd`) | SD update search conditional on Standby flag (DOC-D, audit §1) | backup firmware exposes mass storage (DOC, R2) | **no** | only interface exposed (EXP, §4); file roles (DOC, R2/QT); USB documented for charging (DOC, Notice); pins (DOC-D) |
| `cmd` file on the storage | external (USB) | one-way commands | — | 4 commands: set/reset onboarding, create, delete (device-key encrypted) | no | no | **no** | DOC, R2 "cmd" |
| microSD card (SDMMC2) | inside | — | same files | same | same | — | **no** | DOC, R2 |
| Wi-Fi access point (ESP32, association mode) | radio | yes: JSON over TCP 192.168.4.1:3334 | no | `LINK_FAH`, `SCAN_WIFI`, `LIST_WIFI`, `ADD_WIFI`, `REMOVE_WIFI`, `FACTORY_RESET` | no command documented | `FACTORY_RESET` (contents and settings) | **no** | DOC, R2; association mode and factory reset through the app (DOC, Notice) |
| Wi-Fi station → manufacturer backend | radio | yes (HTTPS) | content sync | account linking | **yes, user path**: "passe automatiquement en mode Synchronisation pour effectuer ses mises à jour" | INC | **no** (bootloader check) | DOC, Notice; endpoint (DOC, R2) |
| Official mobile application | — | via Wi-Fi | yes | yes | triggers the sync | factory reset | **no** | DOC, Notice |
| ESP32 internal link (SDIO, ESP-AT) | inside | STM32 ↔ ESP32 | — | — | OTA partitions exist | INC | not exposed | DOC (R2), DOC-D |
| ESP32 UART0 / download mode | inside | yes | ESP32 flash | — | — | — | would not run code on the STM32 (HYP) | DOC (Espressif) |
| UART4 console (STM32) | pads inside | logs | — | — | — | — | **no** | DOC (R2) |
| Factory test mode | inside | yes | — | factory | — | — | **out of scope, never used** | DOC, R2 |
| NFC (ST25DV) | radio | INC | INC | INC | — | — | **no** | DOC, R2 |
| SWD | pads inside | yes | RAM only under RDP 1 (HYP) | — | — | — | dev only | DOC (RM0431); pads EXP on v3-a |
| STM32 system bootloader (BOOT0) | inside | serial loader, protocol INC | refused under RDP 1 | — | — | unprotect = mass erase | **no** | DOC / INC (DS12536, audit §8) |
| Buttons (Home, OK, Pause, wheel) | external | — | — | settings menu (Home 3 s), sync (OK 3 s), "About" shows the firmware version | sync | — | **no** | DOC, Notice; no boot-time combination documented |

## 4. Observations on a real V3 (summary)

Details, commands and limits: [experiments-v3.md](experiments-v3.md).

| # | Hypothesis | Result | Status |
|---|---|---|---|
| H1 | Over USB the V3 exposes only mass storage | confirmed: 1 configuration, 1 interface (class 08 / SCSI 06 / Bulk-Only 0x50), endpoints 0x81 bulk IN and 0x01 bulk OUT (512 B), no alternate setting, no DFU / CDC / HID / vendor interface | EXP |
| H2 | DFU is reachable through the Lunii USB-C socket | invalidated in normal mode (no DFU runtime interface, EXP); ROM DFU and board routing unresolved | EXP / INC |
| H3 | The USB stack is ST's USB device library (MSC class) | consistent: SCSI identity "STM / Product / 0.01", endpoint numbers, string indexes 4/5, self-powered 100 mA, bcdUSB 2.01 | HYP (strong) |
| H4 | Link speed | 480 Mb/s (high speed, internal HS PHY of the F730) | EXP |
| H5 | Firmware version readable without secrets | `.md` header: V3 layout (md version 6), firmware **3.1.5** | EXP |
| H6 | Storage layout matches R2 | root files `.md .pi .cfg .bgt .logo version uplugged etc/ .content/` present; `wifi.prefs` absent | EXP |
| H7 | Read-only observation writes nothing | macOS block-storage write counter: 0 bytes / 0 operations before and after full inventories | EXP |
| H8 | A writable mount on a Mac leaves traces | `.fseventsd`, `.Spotlight-V100`, `._.pi` present (dated 2025, before this study) | EXP |
| H9 | The device downloads firmware updates by itself | yes, during Wi-Fi synchronisation (Notice); archived sync requests software reset after staging, 3.1.5 handoff INC | DOC-D / INC |
| H10 | A user recovery or unlock mode is documented | factory reset includes firmware reinstallation per FAQ, owner unlock INC | DOC / INC |
| H11 | USB mode can be entered on hot-plug or while switched off | invalidated: only at boot with the cable plugged; switched off = charging only | EXP |
| H12 | The bootloader enumerates on USB | not observed: nothing enumerates before the main firmware's "USB" screen (≈ 14 s after power-on) | EXP (watcher resolution) |
| H13 | `.md` holds the running firmware version | yes on `v3-a`: string "3.1.5" at 0x02, same as the "About" screen | EXP |
| H14 | The storage is reliably readable over USB | no on `v3-a`: read stalls and USB resets under sustained reads, at varying places; cause INC (hub, cable, SD card or firmware) | EXP |

Pending experiments, which need the maintainer: [experiments-v3.md §Next](experiments-v3.md#next-experiments).

## 5. Feasibility matrix of programming methods

"Allowed" = within the project rules (§1). The **keeps data** column is
informational only: it is no longer a requirement.

| Method | No opening, no programmer | Runs our code | Keeps data (info) | Allowed | Verdict |
|---|---|---|---|---|---|
| Official `fa.bin` (USB storage or Wi-Fi) | yes | **no** (signature) | yes | yes | official firmware only |
| Backup firmware recovery | yes | no | yes | yes | official firmware only |
| Downgrade to an older signed firmware | yes | no | yes | yes | official firmware only |
| Factory reset (app, `FACTORY_RESET`) | yes | no | no | yes | includes official firmware reinstallation (DOC, FAQ), protection state INC |
| `cmd` file commands | yes | no | — | yes | no firmware command (DOC, R2) |
| ESP32 OTA / ESP-AT | yes (if exposed) | not on the STM32 | INC | INC | does not address STM32 execution |
| SWD load in RAM | **no** | HYP, until reset | yes | yes (dev) | development only |
| STM32 system bootloader | INC | INC | no | requires documented procedure | no closed-case path demonstrated |
| RDP 1 → 0 then our bootloader | **no** (SWD) | yes, permanently | no | allowed with explicit consent (ADR 0015 rule 7) | invasive; acceptable loss, not acceptable access |
| Manufacturer signature, or manufacturer unlock with full erase | yes | yes | no (acceptable) | **needs the manufacturer** | the only route identified that fits §1 |

## 6. Minimal validation program

`firmware/boards/lunii-v3/hello_main.c` → `build/firmware/lunii-v3-hello-ram.elf`
(≈ 4 KiB): BSP only (no app manager, MP3, FatFs, network or profile);
prints `tick N` on UART4 every second. **UART only**: the backlight (PE9)
is deliberately not driven, because its circuit and safe drive (PWM
frequency, per-device maximum level stored at 0x0800BE98, DOC R2) are not
documented and a low duty cycle alone does not bound the peak current.
Verified offline: builds with `-Werror`, the post-build guard confirms every
loadable section is in SRAM, `nm` shows no application, MP3, FatFs,
network, profile or GPIO-output symbol. It is meant for a development
platform prepared by a documented method (opened `v3-a` with SWD, or an
authorised STM32F72x board), **never for a locked Lunii**.

## 7. Questions

### For Lunii

1. Do you offer, or would you offer, an **unlock procedure with full erase**
   (for example for devices out of warranty or end of life), after which the
   owner may install any firmware? Loss of data, of the official firmware
   and of the return path is acceptable to us.
2. Would you sign, or provide a signing path for, an open-source firmware
   (GPL-3.0) after review?
3. Is there a maintenance or recovery mode reachable by the owner (button
   combination, file, USB mode) that we should know about, and is it
   documented?
4. Which version and source are used for factory reinstallation? Does
   3.1.5 still request a software reset to apply Wi-Fi updates?
5. Is the ESP32 firmware updated over the air, and is it locked (secure
   boot, flash encryption)?
6. End-of-life policy: when a model stops being supported, would you
   offer a signed owner installer or documented unlock?
7. What use of your trademarks would you accept for a compatible, clearly
   independent project?

### For the author of Lunii_v3.RE

1. Which bootloader and main firmware versions were analysed? Have you looked
   at 3.1.4 / 3.1.5, and did the update flow or the USB descriptors change?
2. Is the "update only when USB is plugged" condition still true, and how
   does a Wi-Fi-downloaded update get applied?
3. Does the backup firmware expose the same USB identity (VID/PID, SCSI
   strings) as the main firmware?
4. Does the bootloader itself ever enumerate on USB?
5. Is anything known about an official unlock, erase or service procedure
   (other than the factory test mode)?
6. Is the backlight circuit (driver, PWM frequency used by the firmware,
   meaning of the per-device maximum level) documented somewhere?
7. Are the `.md` hardware version fields (offsets 0x38/0x3C) big-endian, and
   do they map to the board revision straps PD0/PD1/PD3/PD4?

## Sources

- Notice "Ma Fabrique à Histoires, modèle 3" (official user manual, PDF
  distributed by retailers): buttons, Wi-Fi synchronisation and updates,
  factory reset through the application, repair through the after-sales
  service. Read 2026-12-16; not redistributed.
- Lunii_v3.RE (R2): ANALYSIS_v3.md (SD files including `cmd` and `version`,
  `.md` layout, upgrade steps, backup firmware, test mode, Wi-Fi, backend),
  HARDWARE_v3.md, CIPHERING_v3.md — local clone, not redistributed.
- Lunii.QT: `pkg/api/device_lunii.py`, `pkg/api/firmware.py` — local clone.
- ST [AN2606](https://www.st.com/resource/en/application_note/cd00167594-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf),
  [AN4946](https://www.st.com/resource/en/application_note/an4946-migration-of-microcontroller-applications-between-stm32f72xxxf73xxx-and-stm32f74xxxf75xxx-microcontrollers-stmicroelectronics.pdf),
  [AN3155](https://www.st.com/resource/en/application_note/an3155-usart-protocol-used-in-the-stm32-bootloader-stmicroelectronics.pdf);
  [ST community](https://community.st.com/t5/stm32-mcus-security/once-in-the-system-bootloader-is-there-a-way-to-update-a-readout/m-p/242341)
  on RDP. RM0431 (RDP levels).
- Espressif: ESP32 boot modes, ESP-IDF OTA, ESP-AT.
- Our observations: [experiments-v3.md](experiments-v3.md) (raw captures kept
  locally under `bench-results/`, never in Git).
