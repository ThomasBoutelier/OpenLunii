# Journal des modifications

Format inspiré de [Keep a Changelog](https://keepachangelog.com/fr/1.1.0/).

## [Non publié]

- Proposed ADR 0016 and a host-only V3 boot model covering signed releases, trial confirmation, interrupted updates, rollback and recovery. No persistent loader or target writes.

- V3 hello UART and debugger counter RAM builds with enforced budgets and vector checks. Receive-only hello session and first-bench wiring guide. Compiled only.

- V3 audit of archived signed images, software reset and USB descriptors. The Lunii reset FAQ includes firmware reinstallation. Read-only diagnostics flag update filenames without reading their contents and distinguish missing USB evidence from a negative observation.

- Installation feasibility study for the V3 (interface map, feasibility matrix, limitations, questions for Lunii and for the author of Lunii_v3.RE), with first experiments on a real V3 over USB (`docs/installation/experiments-v3.md`): only a mass-storage interface, firmware 3.1.5. No documented method identified (not a proof of impossibility). Requirement relaxed: data and official firmware need not be kept. Now the immediate priority.
- `tools/diagnostics/lunii_observe.py`: read-only USB and storage observation, tested on macOS with a plugged V3 (cached USB descriptors and endpoints, Lunii identity check of the volume, device write counter, serials redacted, bounded `.md` reads, errors recorded, incomplete snapshots refused in diffs, no overwrite).
- `lunii-v3-hello-ram`: minimal validation program (BSP only; UART4 ticks only, backlight not driven).
- ADR 0014: the V3 becomes the only actively developed target; V2 and V1 become legacy (tag `v2-final`, docs/hardware/legacy/, revival guide). V2 board, QSPI layouts, dual-boot budget, V2 bootloader CRC tool and V2 backup tool removed from `main`.
- Lunii V3 board with central hardware profiles (amplifier PAM8019/MAX9792, charger MCP73833/BQ25170), explicit `OL_V3_PROFILE` selection checked against the PD3/PD4 straps; amplifier diagnostics refuse a mismatch. Images `lunii-v3-*-ram`.
- RAM-only V3 memory budget (whole application in SRAM), `load_regions` in budget files.
- Bench tools: single V3 policy (RDP 1 required, RAM only), no `--target`; flash-targeting ELF fixtures built at test time.
- CI: V3 firmware job, Audiobookshelf integration job, concurrency with cancel-in-progress, push on main + pull requests only.
- Docs: compatibility matrix, installation research framing, target architecture, migration audit and report.
- ADR 0013: the V3 may be used for milestones 1–2 in RAM only (RDP 1 kept); explicit `--target v3` / `TARGET=v3` bench mode, distinct `v3:<name>` confirmation, backup still V2-only; V3 variant of the first bench session.
- Added Audiobookshelf integration test suite against a real Docker container (Audiobookshelf 2.39.0) with POSIX blocking TCP transport (posix_net), authentication error mapping (OL_ERR_AUTH on 401/403), HTTP Range download resumption, progress sync round-trips, and offline sync queue replay under container pause/unpause.

- Added STM32F7 SDMMC2 driver (ol_sdmmc) and FatFs read-only integration with pure protocol helpers (ol_sd_proto) and host unit tests (test_sd_proto), plus independent RAM diagnostics for SD card verification (diag-sd) and MP3 playback (diag-mp3) with low-volume safety clamping (<= 1/16 full scale) and pop-free PAM8019 amplifier sequencing.

- Added STM32F7 hardware drivers (ol_clock, ol_amp, ol_audio_dac, ol_lcd_ili9341) and independent RAM-only diagnostic firmwares (diag-input, diag-audio, diag-lcd) with French/English PASS/FAIL verdicts, bounded ready-flag timeouts, pop-free amplifier sequencing, and automated host source guards for register access safety.

- Added portable driver helpers (ol_tone, ol_amp_seq, ol_ili9341_seq) in firmware/app/hw/ with host unit tests for sine tone generation, amplifier pop-free sequencing, and ILI9341 display initialization and windowing.

- Added a portable app manager with one shared arena for audiobooks and settings, continuous playback across app switches, immediate saves on explicit events and periodic saves limited to one per 30 seconds (ADR 0005).

- Added timestamped UART bench sessions, guarded RAM bring-up, French diagnostics and GPIO transition reports.

- Added a measurement-only V2 firmware link with enforced QSPI, RAM and stack budgets and a GCC stack report.

- Added a portable HTTP and Audiobookshelf client for books and podcasts, with resumable downloads and a durable offline progress queue tested against an in-memory server.

### Ajouté — rendu graphique et simulation

- Lecture partielle par le port FS et rendu par bandes RGB565 des quatre
  écrans avec couvertures BMP, vignette et police latine accentuée.
- Simulateur SDL2 avec lecture MP3, réglage de volume, batterie faible,
  coupure simulée, extinction propre et export PPM.
- Carte sonore de démonstration générée par FFmpeg, outil de rendu PPM
  autonome et tests du rendu et de l’audio sur ordinateur.

### Ajouté — 2026-12-15 (itération 1)
- Structure du dépôt, Makefile, CMake hôte et cible, CI (inactive).
- Toolchain ARM GNU 14.3.rel1 locale (`make toolchain`), dépendances
  vendorisées et épinglées (CMSIS, jsmn, minimp3).
- Logique applicative portable : entrées (anti-rebond, appui long,
  encodeur), bibliothèque et `metadata.json`, lecteur (machine à états),
  minuterie, progression A/B résistante aux coupures, navigation UI,
  décodage MP3 en flux (minimp3), conversion PCM → DAC 12 bits, composition
  `ol_app` avec politique de sauvegarde.
- 60 tests unitaires, 9 tests d'intégration et 16 tests Python (outils),
  sous ASan/UBSan.
- Simulateur terminal (`make sim`).
- Firmware de bring-up Lunii V2 (console UART4, identification, explorateur
  GPIO passif), variantes RAM et QSPI ; garde-fou d'adresses ELF.
- Outils : import de livres audio (FFmpeg), sauvegarde SWD en lecture
  seule, analyse/empaquetage `fa.bin` V2 verrouillé, lancement en RAM.
- Documentation : matériel V1/V2/V3 avec statuts, matrice GPIO,
  cartographie mémoire, méthodes de démarrage, guide des premières
  manipulations, 6 ADR, références et licences.
