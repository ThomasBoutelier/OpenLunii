# 0014 — The V3 becomes the only actively developed target; V2 and V1 become legacy

Status: accepted (2026-12-16), decided by the maintainer. Supersedes
ADR 0002, 0008 and 0012; amends ADR 0013.

> **Amended by [ADR 0015](0015-permanent-rules-and-phase-restrictions.md)** (2026-12-16): point 8 is generalised (any device we own and designate, explicit consent per operation, never triggered by a tool); point 9 becomes permanent rule 6.

## Context

- The maintainer owns one STM32-based Lunii, `v3-a`, a V3 (ADR 0013), and
  two V1 units. No V2 is available, and none is planned.
- Iterations 1–3 produced V2-oriented code: board definitions, bring-up
  and diagnostic firmwares, a QSPI `fa.bin` layout and dual-boot budget,
  a CRC model of the V2 bootloader, and a read-only SWD backup tool that
  requires RDP 0. None of it has run on any device.
- Per the decompiled official firmware (DOC-D, docs/hardware/gpio-matrix.md),
  most V3 wiring matches the V2: console, buttons, wheel, screen, DAC
  audio, SD card, clocks. The differences sit in a few places that change
  between V3 board revisions too: amplifier (PD3), charger (PD4), jack
  detection (analog), USB presence (PB13), revision pins, NFC bus, ESP32 on
  SDMMC1.
- Keeping two hardware targets alive without a V2 to test on would mean
  maintaining code that nobody can validate.

## Decision

1. **The V3 is the only actively maintained hardware target.** Tools,
   build, CI and docs target it by default and exclusively.
2. **The V2 is a legacy target.** Its last complete state is tagged
   `v2-final` (commit `72e3c2d`). V2-only code leaves `main`: board files,
   QSPI linker scripts and budgets, the V2 bootloader CRC tool, the V2
   backup tool and their tests. Reverse-engineering findings and hardware
   documentation are kept under `docs/hardware/legacy/` and
   `docs/reverse-engineering/`. The way back is documented in
   `docs/hardware/legacy/README.md`.
3. **The V1 leaves the active goals.** Its observations stay in
   `docs/hardware/legacy/lunii-v1/`.
4. **Generic code is kept and shared**: `firmware/app/` (system core,
   applications, services), the STM32F7 drivers, the simulator, the tests
   and the tools that are not V2-specific. Only one implementation is
   kept where one is enough.
5. **V3 board revisions are described by hardware profiles**
   (`firmware/boards/lunii-v3/ol_v3_profile.[ch]`): one central table, no
   scattered conditions. The profile is chosen **explicitly** at build
   time (`OL_V3_PROFILE`). The straps PD3/PD4 read at run time only
   **check** that choice; code that drives the amplifier or the charger
   refuses to run on a mismatch, or when a strap changes level with the
   internal pull-down (not driven by the board). Automatic detection stays
   disabled (`OL_V3_STRAPS_VALIDATED = 0`) until the strap meaning is
   confirmed on real boards and recorded in the compatibility matrix.
6. **Memory**: a V3 can only run our code from SRAM today, so the build
   measures the whole application as a RAM-only image
   (`firmware/budget/lunii-v3-ram.json`). Component limits are unchanged.
7. **Milestones** become:
   1. our own code running in RAM on a V3;
   2. an MP3 played from the V3 SD card;
   3. a fully software installation procedure, accessible to the general
      public, **if one exists**. This is a research workstream (USB, SD,
      Wi-Fi/OTA, official recovery), independent from application work.
      Nothing in the application firmware may assume an installation
      method that has not been validated.
8. **Device sacrifice (amends ADR 0013, point 4).** The maintainer accepts
   to sacrifice `v3-a` if research requires it. On `v3-a` **only**, the
   destructive path (RDP 1 → 0, internal flash reprogramming, bootloader
   replacement) becomes admissible as a research step, under all of these
   conditions:
   - a written procedure, reviewed beforehand, stating what is lost
     (device AES key and IV, serial, Wi-Fi credentials: the official
     firmware and content probably stop working for good);
   - the maintainer's explicit go, given at the time of the operation;
   - executed by a human; **no tool ever triggers it automatically**, and
     the tool guards (command blacklist, `gdb_flash_program disable`,
     RDP checks) stay as they are;
   - never on any other device.

   Such a path requires disassembly and is **not** an installation method
   for the general public; it only serves to learn.
9. RDP 2 stays forbidden on every device, and no eFuse of the ESP32 is
   ever written.

## Consequences

- One target to build, test and document. CI builds only V3 images.
- The safety tests that applied to V3 behaviour are kept unchanged; tests
  that only exercised removed V2 features leave with those features (listed
  in the commit that removes them). Bringing the V2 back means restoring
  them from `v2-final`.
- The V2 backup tool has no V3 equivalent: under RDP 1 the internal flash
  is unreadable. A V3 backup of what *is* readable (QSPI if mapped, SD
  card) is a later, separate decision.
- Milestone 3 no longer promises a result: on the V3 the main firmware is
  ECDSA-signed and updates are AES-encrypted (DOC, R2); no non-invasive way
  to run unsigned code is known.

## Alternatives considered

- Keep V2 and V3 side by side: rejected, no V2 to validate on; Git keeps
  the work.
- Detect the V3 revision automatically now: rejected until the straps are
  measured (DOC-D is not EXP).
