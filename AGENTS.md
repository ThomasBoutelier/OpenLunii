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

1. Run our own firmware **in RAM** on a real Lunii V3 (no flash write).
2. Play an MP3 from the V3 SD card.
3. A fully software installation procedure, accessible to the general
   public, **if one exists**: research workstream (USB, SD, Wi-Fi/OTA,
   official recovery), independent from application work
   (docs/installation/README.md, ADR 0014).

**Current priority (2026-12-16): the installation feasibility study**
(docs/installation/feasibility-study.md). Paused meanwhile: full drivers,
new apps, memory optimisation, SDK, Audiobookshelf features. The study is
interoperability work: no exploit, no bypass of cryptographic checks, no
change to protections, no TLS interception, no factory/test-mode command.

Target: **V3 only** (STM32F730 + ESP32-MINI-1, RDP 1, ECDSA-signed main
firmware), RAM execution only (ADR 0013, 0014). Board revisions are
described by hardware profiles (`firmware/boards/lunii-v3/ol_v3_profile.c`),
selected explicitly; see docs/hardware/lunii-v3/compatibility.md.
V2 = legacy (tag `v2-final`, docs/hardware/legacy/); V1 left the goals.
Devices: `v3-a` = the maintainer's V3 (end-of-life, RAM only; destructive
research admitted under ADR 0014 point 8 only). Firmware 3.1.5; faulty
volume knob; since 2026-12-16 fully expendable for the installation study:
writing and deleting on its storage is allowed (stories backed up).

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
   data: AES key, serial, Wi-Fi credentials). On a V3: RAM execution only,
   never RDP 2, never option bytes, never an ESP32 eFuse (ADR 0013). Sole
   exception (ADR 0014 point 8): on `v3-a`, a destructive research step may
   be done **by a human**, following a written and reviewed procedure, with
   the maintainer's explicit go at that time. No tool ever does it.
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
  `firmware/boards/lunii-v3/` (pinout + hardware profiles).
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
make run-ram              # SWD: identify (V3, RDP 1), then load the bring-up IN RAM (no flash write)
make bench-run NAME=v3-a FW=diag-lcd   # bench session: identify, confirm `v3:v3-a`, load in RAM
make test-abs             # Audiobookshelf integration tests (Docker)
cmake -S firmware -B build/firmware -DOL_V3_PROFILE=<profile> ...   # explicit hardware profile
scripts/fetch-third-party.sh   # update pinned dependencies
```

## Key hardware facts (V3, see docs/hardware/lunii-v3/hardware.md, gpio-matrix.md)

All DOC-D (decompiled official firmware 3.1.2) unless stated; nothing EXP yet.
- STM32F730Z8T6, RDP 1: 64 KiB internal flash (Lunii bootloader + device
  data at 0x0800BE00, never touch, unreadable by SWD), 256 KiB SRAM (our
  whole image lives there), QSPI 2 MiB (AT25SF161, DOC).
- HSE 25 MHz, official SYSCLK 96 MHz (bring-up stays on HSI 16 MHz).
- Shared with the former V2: screen 320×240 on SPI4 (PE9/11/13/15); DAC
  ch1 (PA4) + DMA1 S5 + TIM6; SD on SDMMC2; console UART4 PA0/PA1 115200;
  wheel PD10..PD13; buttons PA2/PC1/PC13.
- Revision-dependent (profiles): PD3 amplifier (0 PAM8019 on PC4/PC5/PB0,
  1 MAX9792 on PB0/PB1), PD4 charger (0 MCP73833, 1 BQ25170); revision PD0/PD1.
- V3-specific: USB presence PB13 (active high); jack analog PA6/PA7; NFC
  ST25DV on I2C1 (PB7/PB8); ESP32-MINI-1 on SDMMC1 (PC8..PC12, PD2), ESP-AT.
- Boot: SHA-256 + ECDSA check of the main firmware; AES-encrypted updates.

## Decisions

docs/decisions/README.md (ADR 0001–0014).
