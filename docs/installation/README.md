# Installing OpenLunii on a Lunii V3

**There is no installation procedure today.** OpenLunii runs on a V3 only
from RAM, loaded over SWD by a developer with an opened device (milestone 1,
[first-session.md](../development/first-session.md)); a reset or power cycle
brings the official firmware back. A fully software installation, usable by
the general public, is a major goal of the project (milestone 3,
[ADR 0014](../decisions/0014-v3-only-active-target.md)), not a promise: it may
turn out to be impossible without the manufacturer's keys.

This page frames the research. Nothing here may be implemented in the
application firmware before a method is validated.

## Separate concerns

| Concern | What it is | Where it lives |
|---|---|---|
| Application firmware | OpenLunii itself (`firmware/`), independent of how it gets onto a device | `firmware/` |
| Boot components | any custom stage that would let unsigned code start; none exists | not created |
| Distribution format | how an OpenLunii image is packaged for an installer; undefined until a method exists | not created |
| Installer | puts the image on a device and makes it start | not created (`tools/installer/` when real) |
| Backup | saves what is needed to go back; under RDP 1 the internal flash is unreadable | not created (V2 tool removed, see legacy) |
| Recovery | brings a device back to the official firmware | not created (`tools/recovery/` when real) |
| Diagnostics | bench tools, RAM diagnostics, read-only USB/storage observation | `tools/bench/`, `tools/firmware-flash/run-in-ram.sh`, `tools/diagnostics/lunii_observe.py` |

Three different things must never be confused:

1. **Transfer**: copying bytes onto the device (SD card file, USB mass
   storage, Wi-Fi download). Easy, and proves nothing.
2. **Programming**: the bootloader or an updater writing those bytes into
   QSPI or internal flash. The official V3 bootloader does this only for
   images it accepts.
3. **Authorisation to execute**: the bootloader deciding to jump to the
   image. On the V3 this requires a valid SHA-256 + ECDSA secp256r1
   signature (DOC, R2). This is the real barrier.

## Known V3 facts (statuses per docs/hardware/README.md)

| Fact | Status | Source |
|---|---|---|
| RDP level 1: the debugger cannot read internal flash; RDP 1 → 0 mass-erases it, including device keys and serial | DOC | R2, RM0431 |
| Main firmware checked by SHA-256 + ECDSA secp256r1 before execution | DOC | R2 ANALYSIS_v3 |
| Firmware updates (`fa.bin`) are AES-CBC encrypted with a per-device key | DOC | R2 |
| No anti-rollback of firmware versions | DOC | R2 |
| Backup image at QSPI offset 0x100000, used by the bootloader on failure | DOC-D | bootloader 3.0 |
| The bootloader still tests PA10 for USB presence; the main firmware uses PB13 | DOC-D | firmware 3.1.2 |
| A bootloader without signature check exists (R2 author), unpublished; installing it erases the device data | DOC | R2 |

## Feasibility study

Interface map, feasibility matrix, experiments, limitations and questions for
the manufacturer: [feasibility-study.md](feasibility-study.md); experiments
on a real V3: [experiments-v3.md](experiments-v3.md). Conclusion
(2026-12-16): in the sources studied and on the interfaces observed, no
documented method runs third-party firmware without opening the device
(an absence of identified method, not a proof of impossibility); the only
route identified is the manufacturer (signature, or unlock with full erase).

## Research tracks (none validated)

| Track | Question to answer | Status |
|---|---|---|
| USB (official updater, mass storage) | Which commands or files does the official application send? Can anything reach execution without a signature? | documented: mass storage only, signed updates (study §1–3); E1–E5 to run |
| SD card (`fa.bin`, backup image) | Does the bootloader accept anything unsigned from the SD or the backup slot? Does the missing anti-rollback open a path with an older signed firmware? | documented: no; downgrade stays signed (study §2–3) |
| Wi-Fi / OTA (ESP32) | How are OTA updates fetched and verified? Is the ESP32 firmware (ESP-AT) itself a path? | documented in part: same bootloader check; device-side download INC |
| Official recovery | What does the manufacturer's recovery do, and what does it restore? | documented: backup firmware restores official firmware only |
| Signed-firmware behaviour | Can an official signed firmware be made to load our code (file formats, parsers)? | **out of scope**: would be vulnerability research (study scope) |
| Bootloader replacement on `v3-a` | Learning only (requires disassembly, destroys device data): ADR 0015 rule 7 | not started |

Rules for every track (AGENTS.md, ADR 0015): no exploit, no bypass of
cryptographic checks, no search for the manufacturer's keys; prefer
non-destructive steps; no tool triggers a flash write, an erase, an RDP or
option-byte change; never RDP 2 or an ESP32 eFuse; any irreversible step is
a reviewed written procedure performed by a human with the maintainer's
explicit go, on a device we own and designated for it; no Lunii firmware,
key, identifier or dump is ever committed or published.
