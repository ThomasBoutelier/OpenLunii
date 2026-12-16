# Installation feasibility study — Lunii V3

Date: 2026-12-16. Question: **can a general-public user install OpenLunii on
a Lunii V3 without opening it, using mechanisms compatible with the
device's existing security?** This is an interoperability study of
documented interfaces, not vulnerability research: no exploit, no bypass of
cryptographic checks, no change to hardware protections (AGENTS.md,
ADR 0013, ADR 0014).

Statuses (docs/hardware/README.md): **DOC** public documentation or
published community analysis; **DOC-D** our reading of the decompiled
official firmware; **EXP** observed on our own device; **HYP** hypothesis;
**INC** unknown. "R2" = the community analysis Lunii_v3.RE (ANALYSIS_v3.md,
HARDWARE_v3.md, CIPHERING_v3.md); "QT" = the Lunii.QT application source.
Neither is official Lunii documentation; no official Lunii document on
firmware update or recovery internals was found.

## Conclusion

**No documented non-invasive method lets a user run third-party firmware
on a Lunii V3 while keeping its security mechanisms.** Every official path
that writes the main firmware (USB, SD card, backup image) ends in the same
bootloader check: SHA-256 + ECDSA secp256r1 signature with a key held by
the manufacturer (DOC, R2). The paths that do run our code (SWD in RAM,
system bootloader, bootloader replacement) all require opening the device,
and the permanent ones erase the device-unique data (DOC, RM0431, R2).

The only non-invasive route we identified that is compatible with the
security design is **manufacturer cooperation** (questions at the end);
whether the manufacturer would offer it, and on what terms, is INC. The project does not
try to solve this limitation by circumventing protections.

What remains useful without the manufacturer: content management, Wi-Fi
configuration and official-firmware restoration by independent software
(already done by Lunii.QT), and OpenLunii development on opened devices.

## 1. Interface map

Capabilities: C = communication, F = file transfer, Cfg = configuration,
U = official update, R = recovery, P = third-party programming authorised
by the manufacturer.

| Interface | Physical access | C | F | Cfg | U | R | P | Evidence |
|---|---|---|---|---|---|---|---|---|
| USB-C, USB mass storage (STM32 OTG on PB14/PB15) | external, no opening | yes | yes: content packs, `.md`, `.pi`, `fa.bin` | via files (`.md`, `.cfg`, `.pi`) | yes: copy `fa.bin`, reboot with USB plugged | yes: backup firmware exposes mass storage to reload the main firmware | **no** | VID:PID 0483:A341 mass storage (EXP, v3-a); file layout and `.md` (DOC, QT); update steps and backup firmware (DOC, R2); PB14/PB15 (DOC-D) |
| microSD card (SDMMC2) | inside the case (removal = opening, INC whether socketed) | — | same files as USB | same | `fa.bin` read by the bootloader **only if USB is plugged** | — | **no** | DOC, R2 boot logs |
| Wi-Fi access point (ESP32, onboarding) | radio, no opening | yes: JSON over TCP 192.168.4.1:3334 | no | yes: `LINK_FAH`, `SCAN_WIFI`, `LIST_WIFI`, `ADD_WIFI`, `REMOVE_WIFI`, `FACTORY_RESET` | no command documented | `FACTORY_RESET` (settings) | **no** | DOC, R2 "Wifi" |
| Wi-Fi station → manufacturer backend | radio | yes (HTTPS) | content sync | account linking | endpoint `GET /devices/<SNU>/firmware?installed=<v>` exists; whether the device downloads updates by itself is INC | INC | **no** (signature still checked by the bootloader) | DOC, R2 "Backend" |
| Official desktop/mobile application | — | through USB and Wi-Fi above | yes | yes | yes: per-device `fa.<SNU>.v3xx.bin` from the backend, authenticated user | INC | **no** | DOC, QT `firmware.py` |
| ESP32 internal link (SDIO on SDMMC1, ESP-AT) | inside only | STM32 ↔ ESP32 | — | — | ESP-IDF OTA partitions `ota_0`/`ota_1` exist | INC | not exposed to the owner | DOC (R2 boot log), DOC-D (pins) |
| ESP32 UART0 / download mode (strapping pins) | inside only | yes | ESP32 flash | — | — | — | manufacturer authorisation INC; would not run code on the STM32 (HYP) | DOC (Espressif); location on the PCB INC |
| UART4 console (STM32) | pads inside | bootloader and firmware logs | — | — | — | — | **no** | DOC (R2 logs, pads photo) |
| Factory test mode (shell on the console) | inside | yes | — | yes (factory) | — | — | factory personalisation and test interface; **out of scope, never used** | DOC, R2 "Test Mode" |
| NFC (ST25DV, I2C1) | radio | INC | INC | INC | — | — | **no** | DOC, R2; DOC-D (bus) |
| SWD / JTAG | pads inside | yes | RAM only under RDP 1 (HYP: not yet tried on a V3) | — | — | — | manufacturer authorisation INC; dev only (milestone 1) | DOC (RM0431); pad continuity EXP on v3-a |
| STM32 system bootloader (BOOT0) | BOOT0 pin inside (INC whether reachable) | USART1 PA9/PA10, USART3 PC10/PC11, USB DFU PA11/PA12, I2C, SPI | under RDP 1: read, write and go refused | — | — | "readout unprotect" = **mass erase** | **no** | DOC (AN2606, AN3155, AN3156; ST forum); see §3 |

Notes:
- The Lunii USB connector is wired to PB14/PB15 (DOC-D), not to PA11/PA12
  where the system bootloader's DFU listens (DOC, AN2606/AN4946): even with
  BOOT0 asserted, DFU through the Lunii USB-C socket is **not expected**
  (HYP, to confirm on the schematic).
- USART3 on PC10/PC11 goes to the ESP32 SDIO lines on the V3 (DOC-D), not to
  an external connector.
- The Wi-Fi access point SSID contains the device serial number (DOC, R2):
  never record it in logs or documents.

## 2. Official update and recovery, as documented

From R2 (bootloader v3.0, firmware 3.1.x), DOC:

1. The bootloader checks the battery, then **only if USB is plugged**
   mounts the SD card and looks for `fa.bin`.
2. `fa.bin` is AES-CBC encrypted; QT downloads it per device
   (`fa.<SNU>.v3xx.bin`), consistent with a per-device key (DOC, QT;
   CIPHERING_v3 "Device Key").
3. The bootloader decrypts it, checks SHA-256 + ECDSA, and only then
   erases and writes the main firmware (QSPI 0x90000000), deletes the file.
4. At every boot it checks the main firmware signature; on failure it
   checks and copies the **backup firmware** (QSPI 0x100000, a minimal
   3.1.2 whose role is to expose USB mass storage for a reload).
5. No anti-rollback: any **signed** official version can be installed.

Consequence: transfer (copying `fa.bin`) is open to anyone; programming is
done only by the bootloader; authorisation to execute requires the
manufacturer's signature. The three steps are distinct, and only the last
one blocks.

## 3. Feasibility matrix of programming methods

| Method | No opening | Runs our code | Keeps device data | Manufacturer-authorised | Verdict |
|---|---|---|---|---|---|
| Official `fa.bin` over USB mass storage | yes | **no** (signature) | yes | yes | official firmware only |
| Backup firmware recovery | yes | no | yes | yes | restores official firmware only |
| Downgrade to an older signed firmware | yes | no | yes | yes (no anti-rollback) | official firmware only |
| Wi-Fi / backend update | yes | no (same bootloader check) | yes | yes | official firmware only; device-side behaviour INC |
| ESP32 OTA / ESP-AT update | yes (if exposed) | not on the STM32 | INC | INC | does not address STM32 execution |
| Independent software reproducing the official app (content, Wi-Fi setup, official firmware download for one's own device) | yes | no | yes | interoperability | useful, already done by QT; does not install OpenLunii |
| SWD load in RAM | **no** | HYP (milestone 1 will tell), until reset | yes | INC | development only |
| STM32 system bootloader | **no** (BOOT0) | no under RDP 1 | unlocking erases | INC | rejected |
| Bootloader replacement (RDP 1 → 0) | **no** | yes, permanently (DOC, R2) | **no** (keys, serial erased) | INC | research on `v3-a` only (ADR 0014 point 8) |
| Firmware signed by the manufacturer, or an official unlock mode | yes | yes | INC (depends on the mode offered) | **needs agreement** | only compatible non-invasive route identified (HYP: none exists today) |

## 4. Experiments possible now (no probe, no opening)

On our own devices. The **observation** itself is read-only, with
`tools/diagnostics/lunii_observe.py` (volume mounted read-only, serial
numbers redacted, `.md` read on its first 8 bytes only, outputs under
`bench-results/`, ignored by Git). E4, E5 and E7 also involve **official
actions that change the device's state** (a synchronisation, an official
firmware update, an onboarding): they are ordinary owner operations, but
each one is done only with the maintainer's explicit go, case by case, on
the device chosen for it, after a `snapshot`.

| # | Experiment | Command / action | Answers |
|---|---|---|---|
| E1 | USB identity and interfaces | `lunii_observe.py usb` (Linux also lists interface classes) | is it only mass storage? any DFU/CDC/HID interface? (EXP) |
| E2 | Firmware version | mount read-only, `lunii_observe.py storage <mount>` | V3 model and firmware version from `.md` |
| E3 | Storage layout | same | files and folders the official software relies on |
| E4 | Official synchronisation | `snapshot` before, sync with the official app, `snapshot` after, `diff` | which files the official app writes |
| E5 | Official update (state change, explicit go) | `snapshot` around an official update offered by the official application | `fa.bin` appears, size, removed after install (consistent with R2?) |
| E6 | Behaviour without USB (state change possible, explicit go) | during E5, before plugging USB: reboot with the official `fa.bin` present | confirm "update only with USB plugged" (EXP) |
| E7 | Wi-Fi onboarding, user-visible steps (state change, explicit go) | follow the official onboarding; note screens and timings only | which steps an independent tool would reproduce; **do not record the SSID** (serial) |

Not done: interception of TLS traffic, sending test-mode or factory
commands, modifying `.md` or any system file, ESP32 download mode.

## 5. Minimal validation program

`firmware/boards/lunii-v3/hello_main.c` → `build/firmware/lunii-v3-hello-ram.elf`
(≈ 4 KiB). It depends on the BSP only (no app manager, MP3, FatFs, network
or hardware profile), prints `tick N` on UART4 every second and blinks the
backlight (PE9) at 1 Hz with a 10 % duty cycle during the visible half (the
safe backlight drive is not validated). Verified offline: builds with `-Werror`, the
post-build guard confirms every loadable section is in SRAM, `nm` shows no
application, MP3, FatFs, network or profile symbol. It will run only through
the RAM loader on the opened development device (or an authorised STM32F72x
board), **never installed on a locked Lunii**.

## 6. Technical limitations identified

1. Main firmware execution requires a manufacturer ECDSA signature (DOC, R2).
2. Updates are AES-encrypted, apparently per device (DOC, QT/R2).
3. RDP 1: no debugger access to internal flash; leaving it erases the
   bootloader and device data (DOC, RM0431).
4. System bootloader: needs BOOT0 (inside), its DFU pins are not the Lunii
   USB pins (HYP), and under RDP 1 it refuses read/write/go (DOC).
5. ESP32: no owner-facing programming interface documented; reprogramming it
   would not change what the STM32 executes (HYP, architecture).
6. Recovery always restores official, signed firmware.
7. All sources on internals are community analyses, not manufacturer
   documentation; facts can differ between firmware versions.

## 7. Questions for the manufacturer

1. Do you allow owners to install community firmware on devices they own,
   for example on devices no longer supported?
2. Would you sign, or provide a signing path for, an open-source firmware
   (GPL-3.0) after review, possibly with an explicit warning screen?
3. Is there, or could there be, an official "developer/unlock" mode that
   accepts unsigned firmware after a user confirmation, while keeping the
   device data and the ability to restore official firmware?
4. Could the bootloader public key or verification policy be documented,
   so an independent installer can at least verify images before transfer?
5. Is there an official recovery procedure (beyond the backup firmware)
   that restores a device after any failed installation?
6. Can the device-unique data (keys, serial) be backed up by the owner, or
   restored by you, if a device is unlocked?
7. Does the device download firmware updates over Wi-Fi by itself, or only
   through the application and USB?
8. Is the ESP32 firmware updated over the air, and is it locked (secure
   boot, flash encryption)?
9. End-of-life policy: when a model stops being supported, would you
   release signing keys or an unlock tool so devices can live on?
10. What use of your trademarks would you accept for a compatible,
    clearly independent project?

## Sources

- Lunii_v3.RE (R2): ANALYSIS_v3.md (upgrade steps, backup firmware, test
  mode, Wi-Fi, backend), HARDWARE_v3.md, CIPHERING_v3.md — local clone,
  not redistributed.
- Lunii.QT: `pkg/api/device_lunii.py` (`.md` layout), `pkg/api/firmware.py`
  (per-device firmware download) — local clone.
- ST [AN2606](https://www.st.com/resource/en/application_note/cd00167594-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf)
  (system memory boot mode), [AN4946](https://www.st.com/resource/en/application_note/an4946-migration-of-microcontroller-applications-between-stm32f72xxxf73xxx-and-stm32f74xxxf75xxx-microcontrollers-stmicroelectronics.pdf)
  (F72x/F73x bootloader pins), [AN3155](https://www.st.com/resource/en/application_note/an3155-usart-protocol-used-in-the-stm32-bootloader-stmicroelectronics.pdf)
  (USART bootloader protocol, readout unprotect); RDP behaviour also
  discussed on the [ST community](https://community.st.com/t5/stm32-mcus-security/once-in-the-system-bootloader-is-there-a-way-to-update-a-readout/m-p/242341).
  To re-check against the current revisions before relying on details.
- RM0431 (STM32F72x/73x reference manual): RDP levels.
- Espressif: ESP32 boot modes and ESP-IDF OTA (public documentation);
  ESP-AT command set.
- Observations on `v3-a` (EXP): docs/hardware/lunii-v3/hardware.md.
