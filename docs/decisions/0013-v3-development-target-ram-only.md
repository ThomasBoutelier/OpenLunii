# 0013 — V3 as development target for milestones 1–2 (RAM only, RDP 1 kept)

> **Amended by [ADR 0014](0014-v3-only-active-target.md)** (2026-12-16): the V3 is now the only active target, and point 4 admits a destructive research path on `v3-a` only, under conditions.
>
> **Amended by [ADR 0015](0015-permanent-rules-and-phase-restrictions.md)** (2026-12-16): point 4 is a restriction of the milestone 1–2 phase, not a permanent rule. RDP 2 stays forbidden permanently; documented destructive operations need the maintainer's explicit consent.

Status: accepted (2026-12-15), decided by the maintainer. Changes the
"V2 first" target order of AGENTS.md for milestones 1 and 2 only.

## Context

- The maintainer's only STM32-based unit, `v3-a`, is very probably a
  **V3**: ESP32-MINI-1 present, QSPI flash 25SF161B (2 MiB), PCB
  "V3.0 H0-EALUN-KMD02" identical to the board documented by Lunii_v3.RE
  (EXP, docs/hardware/lunii-v3/hardware.md). The two spare units turned out
  to be V1 (chip-on-board MCU). No V2 is available.
- V3 facts (DOC, R2): STM32F730Z8T6, **RDP level 1**, main firmware
  checked by SHA-256 + ECDSA in the bootloader. Device-unique data (AES
  key/IV, serial, Wi-Fi AP credentials) live in internal flash
  0x0800BE00–0x0800BE9A and are **unrecoverable if erased**.
- RM0431: under RDP 1, a debugger connection blocks access to internal
  flash and backup SRAM; SRAM and peripherals remain accessible. Going
  from RDP 1 to RDP 0 mass-erases internal flash. RDP 2 disables debug
  forever.
- Per R2 and our GPIO matrix (DOC-D), the V3 uses the same pins as the V2
  for display (SPI4), SD (SDMMC2), DAC audio (PA4), console (UART4
  PA0/PA1), buttons and wheel. Differences: two amplifier variants (PD3 =
  1 → MAX9792 driven by PB0/PB1; 0 → PAM8019 on PC4/PC5), ESP32 on SDMMC1,
  NFC on I2C1, 2 MiB QSPI.
- The maintainer considers `v3-a` end-of-life and accepts the risk to it.

## Decision

1. Milestones 1 (our code running in RAM) and 2 (MP3 from the SD card)
   may be reached on a **V3**. V2 remains a first-class target; milestone
   3 (install without disassembly) stays defined on the V2 (ADR 0008,
   0012), whose bootloader only checks a CRC.
2. On a V3 the tools allow **RAM execution only**, through an explicit
   target: `--target v3` / `TARGET=v3` / `OL_TARGET=v3`. The default
   target stays V2 and behaves exactly as before.
3. V3 target rules, enforced by `tools/bench/lunii_probe.py` and tested in
   `tools/bench/test_bench_safety.py`:
   - DEV_ID 0x452 and a readable FLASH_OPTCR are required; RDP must be
     level 1. RDP 0 under the V3 target is refused (device probably
     mis-identified); RDP 2 is always refused.
   - The flash-size register may be unreadable under RDP 1: tolerated for
     V3 only.
   - The backup tool has **no** V3 mode: it refuses any RDP 1 device,
     whatever the environment.
   - The RAM loader uses the same commands as for the V2 (`reset halt`,
     `load` into SRAM, set SP/PC, `detach`); `gdb_flash_program disable`
     and the command blacklist are unchanged.
   - The interactive confirmation differs: the operator types
     `v3:<device name>`.
4. **Forbidden on any V3, by this ADR:** RDP regression (1 → 0), RDP 2,
   option-byte changes, any flash or QSPI write or erase. Replacing the
   V3 bootloader (the only route to a permanent install) needs its own
   ADR and the maintainer's written consent for that specific device.

## Consequences

- No full backup is possible on the V3 (internal flash unreadable). This
  is accepted for `v3-a`: RAM execution writes nothing, and a reset or
  power cycle restarts the original firmware.
- Open questions, to be answered at the first bench session (each is HYP
  until observed):
  - whether `reset halt` under RDP 1 stops the core cleanly, or the vector
    fetch from protected flash locks it up; fallback to study: `halt`
    without reset while the original firmware runs;
  - whether the bring-up firmware's reads of the unique ID and flash-size
    registers fault under RDP 1 (the console then stops after the banner);
  - whether the QSPI is readable by the debugger under RDP 1 (not needed
    for milestones 1–2; never written);
  - which amplifier variant `v3-a` has (read PD3 with the bring-up GPIO
    explorer before running `diag-audio`; the current amplifier driver
    only knows the PAM8019 control on PC4/PC5).
- The V2 tools, tests and procedures are unchanged.

## Alternatives considered

- Buy a second-hand V2 first: lowest risk, full backup possible; kept as
  the preferred path for milestone 3, not required for milestones 1–2.
- Unlock the V3 (RDP 1 → 0) to gain full control: irreversible loss of
  the device keys and of official content playback; rejected for now.
