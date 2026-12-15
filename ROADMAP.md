# Feuille de route — avancement réel

Légende : ✅ fait et vérifié · 🧪 fait, vérifié uniquement sur ordinateur ·
🚧 en cours · ⏳ à faire · ⛔ bloqué (cause indiquée)

Dernière mise à jour : 2026-12-15.

## Phase 0 — Étude de faisabilité

- ✅ Cloner et étudier les dépôts de référence (branches, commits, licences)
- ✅ Composants V2/V3 identifiés depuis les sources (statuts DOC/HYP)
- 🚧 Matrice GPIO : V3 partiellement DOC, V2 entièrement HYP
- ✅ Comparaison des générations
- ✅ Inconnues listées (docs/hardware/lunii-v2/hardware.md)
- ✅ Méthodes de démarrage étudiées (docs/development/boot-methods.md)
- ✅ Procédures de sauvegarde/restauration documentées (non testées)
- ✅ Liste du matériel à acheter
- ⏳ Relevé physique des cartes (photos, révisions, points de test) — **manipulation**

## Phase 1 — Bring-up matériel V2

- 🧪 Bench session capture and diagnostics tested on the host. First on-device session remains pending ([checklist](docs/development/bench-checklist.md)).

- 🧪 Full application memory budgets checked on the cross-build ([measurements](docs/architecture/memory-budget.md)).

- ✅ Toolchain (ARM GNU 14.3, CMake, Ninja, OpenOCD)
- ✅ Firmware minimal compilable (RAM et QSPI)
- ✅ Scripts d'édition de liens RAM / QSPI + garde-fou d'adresses
- 🧪 Exécution depuis la RAM sans modifier la flash : outil prêt, **jamais exécuté**
- 🧪 Initialisation MCU (HSI, SysTick, FPU, VTOR) : compilée seulement
- 🧪 Logs UART4 : compilés seulement
- 🧪 Lecture des boutons/molette : explorateur GPIO compilé seulement
- ⏳ Sauvegarde SWD de chaque appareil — **manipulation**
- ⏳ Initialiser l'écran (contrôleur et brochage inconnus ; capture SPI recommandée)
- ⏳ Afficher une image
- ⏳ Lire la carte SD (SDMMC2 + FatFs)
- ⏳ Sortie audio (DAC + TIM6 + DMA, activation de l'ampli inconnue)
- ⏳ Produire un signal sonore
- ⏳ Lire un premier MP3 (décodeur 🧪 sur ordinateur)
- ⛔ Installation persistante par fa.bin : algorithme CRC non confirmé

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

🧪 Portable Audiobookshelf catalogue, resumable downloads and offline progress replay (host simulation and ARM compilation).

⏳ Audiobookshelf integration with a live server and V3 transport, profiles, offline-first application integration, Bluetooth, OTA and V1.
