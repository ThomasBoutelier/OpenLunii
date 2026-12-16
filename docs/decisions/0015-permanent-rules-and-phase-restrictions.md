# 0015 — Permanent project rules vs restrictions of an experimentation phase

Status: accepted (2026-12-16), decided by the maintainer. Amends ADR 0013
(point 4) and ADR 0014 (points 8 and 9).

## Context

- Several restrictions written during the first phases (RAM execution
  only, read-only observation, "no flash write on a V3", destructive steps
  on `v3-a` only) were meant for those phases. They were written in
  AGENTS.md and in ADR 0013/0014 as if they were permanent, and were read
  that way.
- The goal of milestone 3 is to find out whether OpenLunii can be installed
  **without opening the device**, including when the installation implies
  a complete and irreversible reset of the device (ADR 0014,
  docs/installation/feasibility-study.md).
- The maintainer clarified which rules are permanent and which belong to a
  phase.

## Decision

### Permanent rules (hold in every phase; changing them needs a new ADR)

1. **No exploit, no bypass of cryptographic checks** (signature,
   encryption, authentication).
2. **No search for, or extraction of, the manufacturer's private keys.**
3. **Publish no secret, cryptographic key or unique device identifier**
   (serial number / SNU, MCU unique ID, USB serial, Wi-Fi credentials,
   volume UUIDs, device keys). Identifying our own development devices
   **locally** is allowed (kept out of Git: `bench-results/`, `backups/`,
   `references/`). Lunii firmware images and decompiled code are never
   redistributed.
4. **No intervention on third-party devices or services without
   authorisation** (other people's devices, the manufacturer's backend
   beyond the normal use of our own account).
5. **No tool triggers a destructive operation automatically** (flash or
   QSPI write or erase, option-byte change, RDP change, mass erase,
   factory reset, deletion of device data). The bench guards (command
   blacklist, `gdb_flash_program disable`, RDP checks;
   tools/bench/test_bench_safety.py) stay and are never weakened.
6. **Never enable an irreversible hardware protection**: RDP level 2 on the
   STM32, ESP32 security eFuses (secure boot, flash encryption, JTAG
   disable, any one-time-programmable bit), or anything else that cannot be
   undone.
7. **Any potentially irreversible operation** (documented destructive
   operations included) needs a written procedure, reviewed beforehand,
   stating what will be lost, and the maintainer's explicit consent, given
   for that device and that operation, at the time of the operation. It is
   performed by a human. The loss of data and of official functions is then
   acceptable.
8. **Prefer non-destructive operations** (reads, execution in RAM) whenever
   they answer the question.
9. Quality and honesty rules of AGENTS.md (statuses DOC / DOC-D / EXP /
   HYP / INC, never claim a driver works when it was only compiled or
   simulated, never weaken a test) are permanent.

### Allowed (permanently)

- Reverse engineering for hardware interoperability; analysis of the
  firmware and of the boot mechanisms.
- Study of the USB, SD, Wi-Fi and ESP32 interfaces.
- Experiments on our own devices.
- Use of documented programming and recovery mechanisms.
- Reconfiguration of hardware protections through the procedures
  documented by the microcontroller manufacturer (for example the
  RDP 1 → 0 regression described by ST, which mass-erases the internal
  flash), under rules 5–7.
- Complete replacement of the firmware and of the bootloader.
- Irreversible loss of data and of official functions, after explicit
  consent (rule 7).

### Phase restrictions

Each experimentation phase may add restrictions of its own, written in a
"Current phase" section of AGENTS.md (or in the phase's document), with a
start date and the condition that ends them. They are not project rules:
when the phase ends, they end. They can only add to the permanent rules,
never relax them.

### Effect on earlier ADRs

- ADR 0013 point 4 ("forbidden on any V3: RDP regression, RDP 2,
  option-byte changes, flash or QSPI writes") becomes a **restriction of
  the milestone 1–2 phase**: during that phase our tools and images run
  from RAM and never program flash or QSPI. It does not forbid a
  documented operation performed by a human under rule 7. RDP 2 stays
  forbidden permanently (rule 6). Bootloader replacement no longer needs
  its own ADR; it needs a written procedure and the consent of rule 7.
- ADR 0014 point 8 ("only on `v3-a`, executed by a human") is generalised:
  a documented destructive operation is admissible on any device we own
  and have designated for it, under rules 5–7. Point 9 is kept as
  permanent rule 6.

## Consequences

- AGENTS.md lists the permanent rules and the current phase restrictions
  in separate sections.
- The tool guards are unchanged: they implement rule 5, which is
  permanent. A documented destructive operation is performed by a human
  under rule 7. No tool executes one, even after an interactive
  confirmation; a tool that would needs a new ADR, its own review and
  tests.
- Milestone 3 now explicitly covers installations that wipe the device.
