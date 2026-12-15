# AGENTS.md — OpenLunii project memory

Read this file entirely before any change (human or AI).

## Vision

**OpenLunii — The open-source audio platform for kids.** A free,
community-driven, modular firmware for Lunii "Ma Fabrique à Histoires"
storytellers (Rockbox-like): reuse the existing hardware entirely,
offline-first, simple for children, parental control of content, privacy
(no mandatory telemetry), community extensibility, and eventually
installation/restoration accessible to non-experts.

The audiobook player is **one application** of the platform (ADR 0010).
Planned apps: audiobooks, podcasts, music, white noise/relaxation,
settings; later interactive stories, quizzes, games, alarms, Home
Assistant/MQTT… None of them may delay the hardware milestones.

OpenLunii is independent and **not affiliated with Lunii**.

## Milestones (strict order)

1. Run our own firmware **in RAM** on a real Lunii V2 (no flash write).
2. Play an MP3 from the V2 SD card.
3. Installable and restorable firmware **without disassembly**, if
   technically possible (ADR 0008, 0012).

Targets: V2 (STM32F730, SWD open, CRC-checked firmware) and V3 (same MCU +
ESP32-MINI-1, RDP 1, ECDSA-signed). Milestones 1–2 may be reached on a V3 in
RAM only, through the explicit `--target v3` mode (ADR 0013); milestone 3 is
defined on the V2. V1 (chip-on-board MCU, likely Sonix) last.
Devices: `v3-a` = the maintainer's V3 (end-of-life, RAM only); no V2 yet.

The maintainer is a systems/DevOps engineer, new to embedded: every
physical manipulation must be described step by step
(docs/development/first-hardware-steps.md, bench-checklist.md).

## Safety rules (mandatory)

1. **Never trigger automatically** any flash write, erase, option-byte
   change, RDP level change or mass erase. No `st-flash write`, no
   `flash write_image`, no `stm32f2x unlock`, no "connect under reset + erase".
   OpenOCD config keeps `gdb_flash_program disable`; tests enforce a
   command blacklist (tools/bench/test_bench_safety.py) — never weaken them.
2. RDP 1 → 0 **erases the internal flash** (bootloader + unique device
   data). Forbidden without verified backup and written consent. On a V3
   it is forbidden outright (ADR 0013): RAM execution only, never RDP 2,
   never option bytes; the default tool target stays V2.
3. Any potentially irreversible operation requires **explicit human
   validation**, case by case.
4. Prefer non-destructive operations: reads, execution in RAM.
5. An official `fa.bin` is **not** a full backup.
6. Never present a hypothesis as a fact. Statuses: DOC / DOC-D / EXP / HYP /
   INC (docs/hardware/README.md).
7. Never claim a driver "works" if it was only compiled or simulated.
8. Do not publish the repository or send device data to external
   services without authorisation. Publication requires the maintainer's
   explicit go after the history audit (docs/development/publication.md).
9. Dumps, backups, serial numbers, keys, secrets, Lunii firmware or
   decompiled code: never in Git (`backups/`, `references/` ignored).

## Quality rules (mandatory)

1. **Never weaken a test to work around a regression.** Existing tests are
   functional contracts: an assertion may only change when the requirement
   itself changes, and that change must be stated and justified in the
   commit message (and in the ADR when it is a design requirement).
2. Any change to a requirement (behaviour, limit, safety rule) is explicit:
   commit message + docs/ADR, never hidden inside an implementation commit.
3. Every new feature, including code written by an AI assistant, is
   reviewed by a second party (human or another agent) and verified by
   running `make test` and `make firmware` before commit.
4. Critical mechanisms (progress persistence, CRC/image checks, backup
   integrity, bench safety guards) get targeted mutation tests where
   relevant: deliberately break the mechanism and check a test fails
   (`scripts/mutation_check.py`).
5. Hardware drivers are "compiled only" until validated on a real device;
   record the validation (date, device, log) in the ROADMAP.

## Architecture (details: docs/architecture/overview.md, ADR 0010)

- `firmware/app/`: portable C11, no hardware dependency, **no dynamic
  allocation**; builds for host and Cortex-M7.
  - `sys/`: system core, app manager (static app table, one shared app arena).
  - `apps/<name>/`: applications (lifecycle: init, activate, event,
    update, render, suspend, close).
  - services: `audio/` (Audio Engine), `player/` (Media Engine), `gfx/`
    (Graphics, band rendering, ADR 0007), `input/`, `progress/`
    (Persistence), `net/` (Networking, ADR 0009), `library/`.
- Ports (`firmware/hal/`, `ol_*_port_t`); desktop implementations in
  `simulator/ports/`; STM32 drivers in `firmware/bsp`, `firmware/drivers`,
  `firmware/boards/<board>/`.
- Super-loop + IRQ/DMA, no RTOS (ADR 0003). Persistence A/B + sequence +
  CRC (ADR 0005). MP3 via minimp3 (ADR 0004). Media model ADR 0011.
- The simulator must use the same app API as the firmware: no
  re-implementation of business logic.

## Conventions

- **Language:** English for code, comments, identifiers and technical
  documentation. `README.fr.md` and user-facing guides may be in French.
  UI strings are user-facing (French first, i18n later). Older French
  comments are being translated; do not mix languages inside a new file.
- License **GPL-3.0-only**; every source file starts with
  `SPDX-License-Identifier: GPL-3.0-only` (third-party files keep theirs).
- Prefixes `ol_` (C), `OL_` (macros); return codes `ol_status_t`
  (0 = OK, negative = error).
- Strict warnings + `-Werror` (host and target); host tests under
  ASan/UBSan. Every new module in `firmware/app/` comes with tests
  (`tests/unit/test_<module>.c`, `ol_test.h`).
- Atomic commits, imperative messages prefixed by area (`app:`,
  `firmware:`, `docs:`, `tools:`, `build:`).
- Every hardware fact cites its source and status. Structural decisions
  get an ADR in `docs/decisions/`. Keep ROADMAP.md and CHANGELOG.md current.
- RAM/flash budgets are checked at build time (docs/architecture/memory-budget.md).

## Useful commands

```sh
make toolchain            # ARM GNU 14.3.rel1 in .toolchain/
make test                 # all CTest suites (C under ASan/UBSan, Python tools)
make firmware             # build/firmware/*.elf (+ size and region checks)
make sim [SD=path]        # terminal simulator
make sim-gui [SD=path]    # SDL2 simulator (real MP3 playback)
make run-ram              # SWD: identify, then load the V2 bring-up IN RAM (no flash write)
make backup NAME=v2-a     # SWD: read-only backup with integrity checks
tools/firmware-flash/lunii_fw_v2.py verify <image>   # bootloader CRC model
scripts/fetch-third-party.sh   # update pinned dependencies
```

## Key hardware facts (V2, see docs/hardware/lunii-v2/hardware.md)

- STM32F730Z8T6: 64 KiB internal flash (Lunii bootloader — never touch),
  256 KiB RAM, QSPI 512 KiB at 0x90000000 (main 256 KiB + backup 256 KiB).
- HSE 25 MHz, official SYSCLK 96 MHz (bring-up stays on HSI 16 MHz).
- Screen 320×240 ILI9341-class on SPI4; audio DAC ch1 (PA4) + DMA1 S5 +
  TIM6, amp PC4 (enable) / PC5 (mute); SD on SDMMC2 4-bit; console UART4
  PA0/PA1 115200; 10-position absolute wheel PD10..PD13.
- Bootloader: CRC-32 (zlib) over [0, ptr), ptr = word at 0x400 & 0xFFFFFF;
  installs /fa.bin (size = ptr + 4, ≤ 256 KiB) — docs/reverse-engineering/v2-bootloader.md.

## Decisions

docs/decisions/README.md (ADR 0001–0013).
