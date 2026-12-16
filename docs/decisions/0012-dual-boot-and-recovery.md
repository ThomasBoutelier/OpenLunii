# 0012 — True dual boot and install/restore without disassembly (V2)

> **Superseded by [ADR 0014](0014-v3-only-active-target.md)** (2026-12-16): the V2 is a legacy target; the work stays under the `v2-final` tag.

Status: proposed (2026-12-15) — study only. Supersedes nothing: ADR 0008
(switching by `fa.bin` reinstallation) remains the **transition**
mechanism. No implementation, no write to any device before the
prerequisites listed at the end.

Facts used (docs/reverse-engineering/v2-bootloader.md, DOC-D): the
bootloader always jumps to 0x90000000; it installs `/fa.bin` (≤ 256 KiB,
CRC-32) on every boot that is not a STANDBY exit; the official main image
v2.22 ends at 0x37414; the backup image v2.16 occupies QSPI
0x40000–0x5DC2B and is copied **without CRC check** to the main half when
the main CRC is invalid; the QSPI erases by 4 KiB sectors (0x20),
32 KiB or 64 KiB blocks (0xD8 used by the bootloader).

## 1. Assessment of the transition mechanism (ADR 0008)

| Topic | Analysis | Status |
|---|---|---|
| Flash wear | One switch erases at most 4 × 64 KiB blocks once and programs ≤ 256 KiB. AT25SF041 endurance is specified around 100 000 program/erase cycles per sector (datasheet, to re-check for the exact part). Ten switches a day ≈ 27 years. **Negligible.** | DOC (order of magnitude) / HYP (exact figure) |
| Duration | 4 block erases (typ. a few hundred ms each, max ~1–2 s) + 1024 page programs (typ. < 1 ms) + reading 256 KiB from SD + CRC: **≈ 3–15 s**. To be measured on the console. | HYP |
| Power cut during erase/write | `fa.bin` is deleted **after** programming: on the next boot the file is still there and the install is retried. If the file were gone, the main CRC fails and the bootloader restores the backup v2.16. Either way the device recovers. | DOC-D (order of operations) / HYP (behaviour on a real cut) |
| Power cut on low battery | The bootloader refuses to continue below the critical threshold when not on USB: the update is not attempted on an empty battery. | DOC-D |
| User data | SD content untouched except `fa.bin` (deleted). QSPI backup half never written. Progress/settings of both firmwares live on the SD. | DOC-D |
| Recovery | Put the official `fa.bin` on the SD and reboot (see §3 for doing it without opening the device). | DOC-D / HYP |
| Limits | 3–15 s per switch, file manipulation in the official → OpenLunii direction, official updates silently replace OpenLunii. Acceptable for a transition, not as a final UX. | — |

## 2. True dual boot without systematic rewrite

The official image must run at 0x90000000 (absolute addresses, not
relocatable). Any true dual boot therefore needs **something at
0x90000000 that chooses**, and a place for OpenLunii.

| Option | Where OpenLunii lives | Who chooses | Writes per switch | Risks / limits |
|---|---|---|---|---|
| **F. Vector shim** | XIP in the free tail of the backup half, **0x5E000–0x7FFFF (136 KiB)** — first 4 KiB sector boundary after the backup image, so the backup's sectors are never erased | a ~1–2 KiB shim appended after the official image in the main half; the user's **own** official image is patched locally (reset vector at offset 4 → shim, CRC recomputed by our tool) | **none** (choice at boot: e.g. OK held) | patching the user's copy of a proprietary binary (local only, never redistributed — legal review needed); official updates remove the shim (falls back to official-only, OpenLunii stays dormant); a bug in our QSPI writer could hit the backup → address whitelist + tests; OpenLunii limited to 136 KiB |
| **G. RAM boot** | file on the SD, loaded into SRAM by the shim | shim as in F | none | everything (code + data) in 256 KiB RAM: ~100 KiB code + ~100 KiB data is plausible for the audiobook app, tight for networking |
| **H. OpenLunii boot manager** | main half (0x90000000) | OpenLunii itself | official must be **re-flashed** to run → not a true dual boot | — |
| **I. Hardware** | larger pin-compatible QSPI chip | — | — | soldering, bootloader assumptions on size; out of scope |

**Preferred target: F (with G as a fallback for development).** It keeps
the bootloader and the backup firmware, never rewrites the main half when
switching, and only requires writing OpenLunii into a region nobody else
uses. It depends on a QSPI programmer of our own (to be written and
proven first in RAM over SWD) and on legal review of the local patch.

## 3. Install and restore without disassembly (milestone 3)

Assumption to verify: the V2 microSD is **not reachable without opening
the case** (HYP); users access it through USB mass storage exposed by the
running firmware.

| Path | How | Requirements |
|---|---|---|
| First install | official firmware exposes the SD over USB → copy `fa.bin` (OpenLunii) → unplug → reboot | official behaviour (HYP: reboot after unplug) |
| Return to official | OpenLunii menu "Return to Lunii firmware" (ADR 0008), or copy the official `fa.bin` through **OpenLunii's own USB mass storage** | USB MSC in OpenLunii (milestone 3 prerequisite) |
| OpenLunii broken but boots | **safe mode**: a button held at power-on starts a minimal USB MSC mode before anything else | early, minimal code path |
| OpenLunii crashes at boot | **boot-failure counter** in an RTC backup register: incremented at boot, cleared after N seconds of healthy run; after 3 failures OpenLunii (or the IWDG reset path) enters safe mode | IWDG always enabled, backup domain write |
| Everything else fails | **rescue by the official backup**: OpenLunii safe mode can invalidate its own CRC word (one 4 KiB sector of the main half) and reset → the bootloader restores the official backup v2.16, which exposes the SD over USB → copy the official `fa.bin` | our QSPI writer, strictly limited to the main half |
| Last resort | SWD (opening the case): load a RAM tool, restore from the user's backup | `make backup` done beforehand |

## Prerequisites (ordered, each needs the maintainer's explicit go)

1. Milestones 1 and 2 reached; full verified backup of the test device.
2. Observe the official update path on the console (conditions, duration,
   behaviour when the battery is unplugged mid-update **only on a
   sacrificial device**).
3. QSPI read/program driver proven **in RAM** on the test device, writing
   only to an erased, unused sector of the backup tail, then reading back.
4. Legal review of option F (local patching of the user's own image).
