# Feuille de route — avancement réel

Légende : ✅ fait et vérifié · 🧪 fait, vérifié uniquement sur ordinateur ·
🚧 en cours · ⏳ à faire · ⛔ bloqué (cause indiquée)

Dernière mise à jour : 2026-12-15 (fin de l'itération 3).

## Jalons matériels (ordre strict, AGENTS.md)

1. ⏳ Notre firmware exécuté **en RAM** sur une vraie Lunii (V2, ou V3 en mode RAM seul : [ADR 0013](docs/decisions/0013-v3-development-target-ram-only.md)) — outils et procédure prêts ([first-session.md](docs/development/first-session.md)), jamais exécutés. Appareil disponible : `v3-a` (V3, SWD repéré par continuité) ; aucune V2.
2. ⏳ Lire un MP3 depuis la carte SD de la V2 — pilotes SD (lecture seule), FatFs, DAC/DMA, ampli et diagnostic `diag-mp3` 🧪 compilés seulement.
3. ⏳ Firmware installable et restaurable **sans démontage** — étudié (ADR 0008, 0012), verrouillé.

## Phase 0 — Étude de faisabilité

- ✅ Cloner et étudier les dépôts de référence (branches, commits, licences)
- ✅ Composants V2/V3 identifiés depuis les sources (statuts DOC/HYP)
- 🚧 Matrice GPIO : V2 et V3 au statut DOC-D (firmware officiel décompilé), à confirmer par mesure
- ✅ Comparaison des générations
- ✅ Inconnues listées (docs/hardware/lunii-v2/hardware.md)
- ✅ Méthodes de démarrage étudiées (docs/development/boot-methods.md)
- ✅ Procédures de sauvegarde/restauration documentées (non testées)
- ✅ Liste du matériel à acheter
- ⏳ Relevé physique des cartes (photos, révisions, points de test) — **manipulation**

## Phase 1 — Bring-up matériel V2

- 🧪 Independent RAM diagnostic firmwares (diag-input, diag-audio, diag-lcd, diag-sd, diag-mp3) and STM32F7 drivers (ol_clock, ol_amp, ol_audio_dac, ol_lcd_ili9341, ol_sdmmc) implemented and host-tested.

- 🧪 SDMMC2 read-only driver and FatFs integration with pure protocol helpers (ol_sd_proto) host-tested.

- 🧪 Bench session capture and diagnostics tested on the host. First on-device session remains pending ([checklist](docs/development/bench-checklist.md)).

- 🧪 Portable hardware driver helpers (ol_tone, ol_amp_seq, ol_ili9341_seq) host-tested.

- 🧪 Full application memory budgets checked on the cross-build ([measurements](docs/architecture/memory-budget.md)).

- ✅ Toolchain (ARM GNU 14.3, CMake, Ninja, OpenOCD)
- ✅ Firmware minimal compilable (RAM et QSPI)
- ✅ Scripts d'édition de liens RAM / QSPI + garde-fou d'adresses
- 🧪 Exécution depuis la RAM sans modifier la flash : outil prêt, **jamais exécuté**
- 🧪 Initialisation MCU (HSI, SysTick, FPU, VTOR) : compilée seulement
- 🧪 Logs UART4 : compilés seulement
- 🧪 Lecture des boutons/molette : brochage DOC-D, décodeur de molette 10 positions testé sur ordinateur, bring-up compilé seulement
- ⏳ Sauvegarde SWD de chaque appareil — **manipulation**
- 🧪 Initialiser l'écran (ILI9341 sur SPI4, brochage DOC-D) : pilote écrit et diag-lcd prêt
- 🧪 Afficher une image : rendu par bandes (mire barres, damier, texte) prêt en RAM
- 🧪 Lire la carte SD (SDMMC2 + FatFs lecture seule, diag-sd prêt en RAM)
- 🧪 Sortie audio (DAC PA4 + TIM6 + DMA1 S5, ampli PC4/PC5 : DOC-D) : pilote écrit et diag-audio prêt
- 🧪 Produire un signal sonore : générateur sinusoïdal 440 Hz borné (≤ 1/16) prêt en RAM
- 🧪 Lire un premier MP3 (décodeur minimp3 + DAC + ampli PAM8019 borné, diag-mp3 prêt en RAM)
- 🧪 Modèle CRC du bootloader confirmé hors ligne sur deux images officielles ; préparation de fa.bin **verrouillée** tant que la restauration n'est pas testée

## Phase 2 — MVP livre audio

- 🧪 ADR 0010 step 1 implemented and host-tested: audiobooks and settings share one foreground app arena.

- 🧪 Bibliothèque (scan, metadata.json, tri)
- 🧪 Machine à états du lecteur (pause, ±30 s, chapitres, fin, erreurs)
- 🧪 Progression résistante aux coupures (A/B, CRC, séquence)
- 🧪 Navigation de l'interface (bibliothèque, lecteur, chapitres, réglages)
- 🧪 Minuterie d'endormissement
- 🧪 Décodage MP3 en flux + saut CBR (minimp3)
- 🧪 Outil d'import (MP3/M4B → format OpenLunii, couverture RGB565)
- 🧪 Simulateur terminal
- 🧪 Rendu par bandes RGB565 des quatre écrans, polices UTF-8 et couvertures BMP
- 🧪 Simulateur SDL2 avec lecture MP3, volume, événement batterie et coupure simulée
- ⏳ Gestion de l'alimentation, batterie, volume
- ⏳ Persistance des réglages

## Phase 3 — Portage V3

- ✅ Étude documentaire du bootloader et des protections (RDP 1, ECDSA)
- ⏳ Procédure de programmation et récupération sûre
- ⏳ Communication STM32/ESP32 (SDIO découvert, protocole à définir)

## Phases 4–5

- 🧪 Portable Audiobookshelf catalogue, resumable downloads and offline progress replay (host simulation and ARM compilation).
- 🧪 Audiobookshelf integration test suite against a real Docker container (Audiobookshelf 2.39.0) with POSIX blocking TCP transport, API key lifecycle, download resumption, progress sync, and offline queue replay under network faults.

⏳ Audiobookshelf integration with a live server and V3 transport, profiles, offline-first application integration, Bluetooth, OTA and V1.
