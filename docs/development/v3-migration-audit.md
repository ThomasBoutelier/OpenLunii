# V3 migration — code audit and component table

Date: 2026-12-16. Baseline: commit `72e3c2d` (end of iteration 3, PR #1),
to be tagged `v2-final` before any removal.

Decision being implemented: the V3 becomes the only actively maintained
hardware target; the V2 becomes a historical target whose work is kept in
Git history; the V1 leaves the active goals (ADR 0014, to be written).

Statuses follow docs/hardware/README.md (DOC, DOC-D, EXP, HYP, INC).
**No driver has run on any device yet**: every "reusable" verdict below means
"the V3 configuration documented by decompilation (DOC-D) matches what the
code does", never "works on a V3".

## 1. Findings that shape the migration

1. **Most of the code is already platform-independent.** `firmware/app/`
   (≈ 40 modules: core, sys, apps, audio, player, gfx, input, library,
   progress, net, hw sequences) has no register or GPIO access and builds for
   host and target. It is reused as-is.
2. **The V2 and V3 share most peripheral wiring** (gpio-matrix.md, DOC-D):
   console UART4 PA0/PA1, buttons, wheel PD10..PD13, screen on SPI4 +
   PE9/PE11/PE13/PE15, DAC PA4 + DMA1 S5 + TIM6, SD on SDMMC2, HSE 25 MHz,
   96 MHz SYSCLK. The differences are concentrated in: amplifier (PD3 selects
   PAM8019 or MAX9792), charger (PD4), jack detection (ADC instead of a
   digital input), USB presence (PB13 instead of PA10), revision pins
   (PD0/PD1, PC2 on some variants), NFC bus (I2C1), and the ESP32 on SDMMC1.
   These are exactly the items a per-revision **hardware profile** must hold.
3. **Today a V3 can only run our code in RAM** (ADR 0013: RDP 1 kept, signed
   firmware, no known non-invasive install path). Consequence: the whole
   image (code + data + stacks) must fit in the 256 KiB of SRAM. The current
   size-check image needs ≈ 46.5 KiB text + 1.9 KiB data + 161 KiB bss
   ≈ 209 KiB: it fits, with little margin. The V3 budget must be a RAM-only
   budget, not the V2 QSPI layout.
4. **Non-invasive installation on a V3 is an open research question, not a
   plan.** Known facts: ECDSA-signed main firmware, AES-encrypted updates,
   RDP 1; the only published way to run unsigned code permanently replaces
   the bootloader, which needs RDP 1 → 0 and erases the device-unique data
   (DOC, R2). Milestone 3 must be restated for the V3 as an investigation
   workstream (USB, SD, Wi-Fi/OTA, official recovery) with no promised
   outcome.
5. **No ESP32 code exists yet.** `ol_net.h` is a transport-agnostic port;
   `ol_http` and `ol_abs` sit above it; the simulator implements it over
   POSIX sockets. The SDIO transport and the ESP-AT protocol layer are to be
   written (ADR 0009 stays valid).

## 2. Component table

Classes: **R** reusable unchanged · **A** reusable after adaptation ·
**V2** V2-specific (leaves `main`, kept under tag `v2-final`) ·
**X** incompatible with the V3 · **P** pending documentary/experimental
validation.

### Firmware — portable code (`firmware/app/`)

| Component | Class | Notes |
|---|---|---|
| core (`ol_common`, `ol_crc32`) | R | |
| sys, app manager, apps (audiobooks, settings), ui | R | |
| audio (`ol_mp3`, `ol_pcm`), player | R | |
| gfx (`ol_gfx`, `ol_render`, `ol_bmp`) | R | same 320×240 screen (DOC-D) |
| input (`ol_input`) | R | logical events; pin mapping lives in the board |
| library, progress (A/B + CRC) | R | |
| net (`ol_http`, `ol_abs*`, `ol_net.h` port) | R | the port is the seam for the future ESP-AT service |
| hw/`ol_sd_proto`, `ol_tone`, `ol_ili9341_seq` | R | |
| hw/`ol_amp_seq` | A | PAM8019 sequence only; a MAX9792 sequence is needed (PB0/PB1, P) |
| hw/`ol_audio_buf.h` | R | |

### Firmware — STM32F7 drivers (`firmware/drivers/stm32f7/`)

| Driver | Class | V3 notes |
|---|---|---|
| `ol_clock` (HSI→PLL 96 MHz, FLASH->ACR latency only) | R | same PLL settings in V3 firmware (DOC-D) |
| `ol_lcd_ili9341` (SPI4, PE9/11/13/15) | R, P | same pins (DOC-D); controller model HYP |
| `ol_audio_dac` (PA4, DMA1 S5, TIM6) | R, P | same (DOC-D) |
| `ol_sdmmc` (SDMMC2, read-only) | R, P | same pins; SDMMC1 is taken by the ESP32 |
| `ol_amp` (PC4/PC5/PB0, PA7 digital jack) | A | depends on PD3 variant; jack is analog on V3 (PA6/PA7 ADC) |
| FatFs glue (`drivers/fatfs`) | R | |
| BSP (`bsp.c`, startup, syscalls) | R | no V2-specific code |
| UART console (in bring-up/diag mains) | R, P | UART4 PA0/PA1 on V3 (DOC + photo); pads on v3-a not yet located |
| GPIO / buttons / wheel | R, P | same pins (DOC-D) |
| Revision pins | A | V2: PD0..PD3; V3: PD0/PD1 (+ PC2 ADC on some variants), PD3 = amp, PD4 = charger |
| USB presence | A | V3: PB13 active high (V2: PA10 active low) |
| Battery / power (ADC3_IN9 PF3) | P | not implemented; PF2 bridge is V2-only |
| Watchdog (IWDG) | P | not implemented; official firmware ≈ 8 s (DOC-D) |
| Charger (MCP73833 / BQ25170 via PD4) | P | not implemented |
| NFC (ST25DV, I2C1 on V3) | P | not implemented; V2 used I2C3 |
| ESP32 SDIO transport (SDMMC1) + ESP-AT | P | not implemented (ADR 0009) |

### Firmware — boards, linker scripts, budgets

| Item | Class | Notes |
|---|---|---|
| `boards/lunii-v2/board.h` | V2 | replaced by `boards/lunii-v3/` with per-revision profiles |
| `boards/lunii-v2/bringup_main.c`, `diag/*.c` | A | move to `boards/lunii-v3/`; console/inputs/amp from the profile |
| `boards/lunii-v2/sizecheck_main.c` | A | becomes the V3 RAM-image size check |
| `linker/stm32f730_ram.ld` | R | same MCU and SRAM; RAM execution is the only V3 path |
| `linker/stm32f730_qspi_v2.ld`, `stm32f730_qspi_v2_app.ld` | V2 | V2 `fa.bin` layout; V3 QSPI image is signed (X) |
| `budget/lunii-v2.json` | A | becomes a V3 RAM-only budget |
| `budget/lunii-v2-dualboot.json` | V2 | ADR 0012 layout, V2 bootloader |
| CMake targets `lunii-v2-*` | V2 | renamed `lunii-v3-*`; `*-qspi` removed |

### Tools

| Tool | Class | Notes |
|---|---|---|
| `tools/bench/lunii_probe.py` | A | V3 mode becomes the default; V2 branch removed |
| `tools/bench/session.py`, `diagnose.py`, `uart_log.py`, `fake_openocd.py` | A | target option simplified to V3 |
| `tools/bench/test_bench_safety.py` | A | keeps every safety assertion; V2-only acceptance tests leave with the V2 code, V3 refusals stay |
| `tools/firmware-flash/run-in-ram.sh`, `openocd/lunii-swd.cfg` | A | → `tools/diagnostics/` or stays; default target V3 |
| `tools/firmware-flash/lunii_fw_v2.py` (+ test) | V2 | V2 bootloader CRC model |
| `tools/firmware-backup/lunii_v2_backup.sh`, `backup_manifest.py` | V2 | V3 internal flash is unreadable under RDP 1; manifest logic may return for a V3 QSPI/SD backup (P) |
| `tools/audiobook-converter/` | R | → `tools/media-converter/` |
| `scripts/*` (budget, regions, stack, history audit, toolchain) | R | |

### Simulator, tests, CI

| Item | Class | Notes |
|---|---|---|
| Simulator (terminal, SDL2, renderer, host ports, fake/posix net) | R | add V3 profile capabilities progressively |
| ABS integration tests (`make test-abs`) | R | |
| Unit and integration tests (24 suites) | R | none is V2-specific except bench and `lunii_fw_v2` tests |
| CI `firmware` job | A | builds V3 targets only |

### Documentation

| Item | Class | Notes |
|---|---|---|
| `docs/hardware/lunii-v2/`, `docs/reverse-engineering/v2-bootloader.md` | V2 | kept, moved under `docs/hardware/legacy/` (knowledge, not code) |
| `docs/hardware/lunii-v1/` | V2 | idem (legacy) |
| `docs/hardware/gpio-matrix.md` | A | V3 first, V2 column kept for reference |
| ADR 0002, 0008, 0012 | — | superseded by ADR 0014 (V2-only premises) |
| ADR 0013 | — | amended by ADR 0014 (V3 becomes the default target) |
| `first-hardware-steps.md`, `bench-checklist.md`, `first-session.md`, `backup-restore.md`, `boot-methods.md` | A | V3 path becomes the main path; V2 backup procedure moves to legacy |

## 3. Migration performed (branch `v3-migration`, 2026-12-16)

| Step | Commit subject | Notes |
|---|---|---|
| Audit | `docs: audit du code pour la migration vers la V3` | this document |
| ADR | `docs: ADR 0014 ...` | supersedes 0002/0008/0012, amends 0013; docs moved to `docs/hardware/legacy/`; revival guide |
| Firmware | `firmware: carte Lunii V3 avec profils matériels ...` | `boards/lunii-v3`, `ol_v3_profile`, V3 RAM images, RAM-only budget |
| Review fixes | `firmware: corrections de la relecture des profils V3 (Codex)` | straps checked with pull-up and pull-down, default profile `none`, full test matrix |
| Tools | `tools: réserver les outils à la V3 ...` | written by Codex, reviewed and integrated by Claude |
| CI | `build: CI V3 seulement ...` | |
| Docs | `docs: documentation publique et de développement pour la V3` | README(s), AGENTS, ROADMAP, CONTRIBUTING, compatibility matrix, installation, architecture |

The directory reorganisation was evaluated in
[../architecture/target-architecture.md](../architecture/target-architecture.md):
only moves that create a real boundary were done (board, legacy docs,
installation docs); the rest is planned with the change that needs it.

## 4. Report: tests, memory budgets, remaining blockers

### Tests

- `make test`: 24 CTest suites, all passing (C under ASan/UBSan, Python
  tools). New: `unit_v3_profile`. Removed with their feature:
  `tools_firmware-flash` (V2 CRC tool) and the V2 backup tests (listed in
  the tools commit).
- `make firmware`: 0 warnings; images `lunii-v3-bringup-ram`,
  `lunii-v3-diag-{input,lcd,audio,sd,mp3}-ram`, `lunii-v3-app-sizecheck`.
- Bench safety suite: 30 tests, RAM-loader tests run against the real V3
  ELFs (also in the CI `firmware-v3` job).
- Mutation checks (each made at least one test fail, then reverted):
  profile check always OK; detection forced on; PD3 ignored; budget load
  region check removed; probe accepting RDP 0 (5 failures); loader
  honouring `OL_TARGET=v2` to skip identification.
- Generic tests kept untouched: audio, persistence, safety guards, storage,
  network, ABS integration (`make test-abs`, now also in CI).

### Memory (RAM-only V3 image, measurement link)

| Region / component | Used | Limit | Capacity |
|---|---|---|---|
| SRAM1 (code + bulk + DMA) | 170 464 | 176 128 | 180 224 |
| DTCM (data, bss, stacks) | 39 104 | 45 056 | 65 536 |
| SRAM2 | 0 | 14 336 | 16 384 |
| mp3 / gfx / net / hw / app | 16 452 / 5 210 / 11 994 / 2 381 / 8 660 | unchanged limits | |

Total ≈ 209.6 KiB of 256 KiB. **The image fits, with ≈ 5.5 KiB left in
SRAM1.** The size check does not yet include the STM32 drivers, FatFs and
the future ESP-AT stack (≈ 25–40 KiB of code, HYP): the complete product
will **not** fit in RAM as laid out today. Options, to decide later: use
SRAM2 and the free DTCM (≈ 26 KiB), a slimmer RAM image per milestone, or an
installation method that allows execution from QSPI.

### Remaining blockers

| # | Blocker | Kind | Next step |
|---|---|---|---|
| B1 | No ST-LINK probe yet; console UART4 pads on `v3-a` not located | hardware | receive probe; find TP pads for pins 34/35 |
| B2 | `reset halt` under RDP 1 untested (core may lock on vector fetch) | experimental | first session; fallback `halt` without reset (ADR 0013) |
| B3 | Strap meaning (PD3/PD4) is DOC-D, revision pins INC; `v3-a` profile unknown | experimental | bring-up profile line, then set `OL_V3_PROFILE` |
| B4 | MAX9792 amplifier, analog jack, battery/charger, watchdog, NFC not implemented | development | after milestone 1 |
| B5 | ESP32: SDIO transport and ESP-AT protocol not written; AT subset of the official firmware unknown | development | ESP32 UART8 console log, then transport |
| B6 | RAM-only memory margin (see above) | design | decide before milestone 2 integration |
| B7 | No known software installation path on the V3 (ECDSA, AES, RDP 1) | research | tracks in [../installation/README.md](../installation/README.md) |
| B8 | Second-party review: the tools part was written by Codex and reviewed by Claude; the firmware part (written by Claude) is reviewed by Codex before the pull request; the pull request itself still needs the maintainer's review | process | pull request review |

Not created now (no code yet): `drivers/nfc`, `drivers/esp_at`,
`services/power`, `services/timers`, `tools/installer`, `tools/recovery`,
`apps/podcasts`, `apps/music`.
