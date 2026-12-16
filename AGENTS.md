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
new apps, memory optimisation, SDK, Audiobookshelf features. The study
follows the permanent rules and the phase restrictions below.

Target: **V3 only** (STM32F730 + ESP32-MINI-1, RDP 1, ECDSA-signed main
firmware); our images run from RAM during the current phase (ADR 0013,
0014, 0015). Board revisions are
described by hardware profiles (`firmware/boards/lunii-v3/ol_v3_profile.c`),
selected explicitly; see docs/hardware/lunii-v3/compatibility.md.
V2 = legacy (tag `v2-final`, docs/hardware/legacy/); V1 left the goals.
Devices: `v3-a` = the maintainer's V3 (end-of-life, RAM only; destructive
research admitted under rule 7 below, ADR 0015). Firmware 3.1.5; faulty
volume knob; since 2026-12-16 fully expendable for the installation study:
writing and deleting on its storage is allowed (stories backed up).

The maintainer is a systems/DevOps engineer, new to embedded: every
physical manipulation must be described step by step
(docs/development/first-hardware-steps.md, bench-checklist.md).

## Permanent rules (ADR 0015; changing them needs a new ADR)

1. **No exploit, no bypass of cryptographic checks** (signature,
   encryption, authentication).
2. **No search for, or extraction of, the manufacturer's private keys.**
3. **Publish no secret, key or unique device identifier** (serial / SNU,
   MCU UID, USB serial, Wi-Fi credentials, volume UUIDs, device keys).
   Local identification of our development devices is fine, kept out of
   Git (`bench-results/`, `backups/`, `references/` are ignored). Keys,
   secrets, device identifiers, dumps, backups, Lunii firmware images and
   decompiled code are **never committed**, not even to a private
   repository.
4. **No intervention on third-party devices or services without
   authorisation.** Do not publish the repository or send device data to
   external services without the maintainer's go (publication needs the
   history audit, docs/development/publication.md).
5. **No tool triggers a destructive operation automatically**: flash or
   QSPI write or erase, option bytes, RDP change, mass erase, factory
   reset, deletion of device data. No `st-flash write`, no
   `flash write_image`, no `stm32f2x unlock`, no "connect under reset +
   erase" in tools. OpenOCD keeps `gdb_flash_program disable`; tests enforce
   a command blacklist (tools/bench/test_bench_safety.py) — never weaken
   them.
6. **Never enable an irreversible hardware protection**: RDP 2, ESP32
   security eFuses or any one-time-programmable bit.
7. **Any potentially irreversible operation** (documented destructive
   operations included) needs a written procedure, reviewed beforehand,
   stating what is lost, and the maintainer's explicit consent for that
   device and that operation, at the time. It is performed by a human; no
   tool executes it, even after a confirmation (a tool that would needs a
   new ADR). RDP 1 → 0 **mass-erases the
   internal flash** (bootloader + device AES key, serial, Wi-Fi
   credentials); an official `fa.bin` is **not** a full backup.
8. Prefer non-destructive operations (reads, execution in RAM) whenever
   they answer the question.
9. Never present a hypothesis as a fact (statuses DOC / DOC-D / EXP / HYP /
   INC, docs/hardware/README.md); never claim a driver "works" if it was
   only compiled or simulated.

Allowed: reverse engineering for interoperability, firmware and boot
analysis, study of USB / SD / Wi-Fi / ESP32, experiments on our own
devices, documented programming and recovery mechanisms, reconfiguring
protections through the microcontroller manufacturer's documented
procedures (rules 5–7), replacing the whole firmware and bootloader,
irreversible loss of data and official functions after consent.

## Current phase restrictions (temporary; they end with their phase)

Phase restrictions only add to the permanent rules (ADR 0015).

- **Milestones 1–2, bench (since 2026-12-15, ADR 0013):** our V3 images run
  from RAM only; tools load into SRAM and never program flash or QSPI.
  Ends when a permanent install method is chosen.
- **Installation feasibility study (since 2026-12-16):** `v3-a` is fully
  expendable: writing and deleting on its storage are allowed, a brick is
  acceptable; destructive documented operations on it follow rule 7.
  Observations are taken on a read-only mount so that differences come from
  the device, not the host. Not done in this phase: TLS interception, the
  factory test mode and its commands. Ends with the study's conclusion.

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
  data at 0x0800BE00, unreadable by SWD; never touched by our tools, erased
  only by a documented operation under rule 7), 256 KiB SRAM (our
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

docs/decisions/README.md (ADR 0001–0015).
