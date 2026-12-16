# Feuille de route — avancement réel

Légende : ✅ fait et vérifié · 🧪 fait, vérifié uniquement sur ordinateur ·
🚧 en cours · ⏳ à faire · ⛔ bloqué (cause indiquée)

Dernière mise à jour : 2026-12-16 (étude de faisabilité de l'installation ; migration vers la V3, [ADR 0014](docs/decisions/0014-v3-only-active-target.md)).

Cible active : **Lunii V3 uniquement**. La V2 est une cible historique (tag `v2-final`, [docs/hardware/legacy/](docs/hardware/legacy/README.md)) ; la V1 sort des objectifs. État par révision : [matrice de compatibilité](docs/hardware/lunii-v3/compatibility.md).

## Chantier A — Installation non invasive

Priorité de recherche. Aucun accès propriétaire documenté identifié.
La perte de données est acceptable en principe. Elle exige toujours une
procédure relue et un accord ponctuel. Préserver la version 3.1.5.

| Tâche | État | Dépendance | Critère de validation |
|---|---|---|---|
| [Étude des interfaces](docs/installation/feasibility-study.md) | ✅ Périmètre public examiné | Notice, FAQ Lunii, documentation ST | Distinguer transfert, programmation et autorisation |
| [Observations X1–X8](docs/installation/experiments-v3.md) | ✅ Une V3, MSC seul en mode normal | Inventaires locaux | Version affichée et métadonnées concordantes, limites des captures consignées |
| [Chaîne de confiance](docs/installation/independent-boot-audit-v3.md) | 🧪 Trois contenus signés | Archives 3.1.2/3.1.3 | Vérifications croisées et contrôles négatifs reproductibles |
| Diagnostic de stockage et USB | 🚧 USB retrouvé après redémarrage, inventaire interrompu (+7 erreurs de lecture, aucune écriture supplémentaire) | Autre câble de données, même port, montage en lecture seule | Nouvelle capture complète, compteur d’écriture stable, aucun identifiant publié |
| Réinstallation, maintenance et fin de vie | ⛔ La FAQ confirme la réinstallation officielle, aucune délégation établie | Documentation constructeur ou réponse à l’étude §7 | Accès externe, autorisation du code et reprise après coupure démontrés ensemble |
| Révision 3.1.5 et coprocesseur | ⏳ Politique interne inconnue | Preuves attribuables à la bonne version | Identifier chargeur, logiciel ESP et politique de mise à jour sans synchroniser v3-a |

Pilotes complets, applications, multimédia, SDK et Audiobookshelf restent suspendus.

## Chantier B — Firmware indépendant

Le travail hors ligne avance indépendamment de l’accès grand public.
Aucun chargement ni changement de protection sur le matériel.

| Tâche | État | Dépendance | Critère de validation |
|---|---|---|---|
| [Preuve RAM minimale](docs/development/hello-ram.md) | 🧪 Deux variantes compilées | ARM GNU 14.3.rel1 | Deux compilations identiques, vecteurs et symboles vérifiés, binaire ≤ 4 Kio et segment ≤ 16 Kio |
| [Banc et console](docs/development/v3-bench-readiness.md) | ⛔ Sonde attendue, PA0 à identifier | STLINK-V3MINIE, mesures hors tension, alimentation vérifiée | Identification acceptée, bannière et trois ticks croissants, retour à la 3.1.5 et journal daté |
| Indication visuelle | ⏳ Compteur SRAM compilé | Session de débogage contrôlée à valider, circuit PE9 inconnu | Incréments observés sur le Mac. Aucun pilotage d’écran avant validation électrique |
| Profils matériels | ⏳ Quatre combinaisons documentaires | Marquages et mesures PD3/PD4 | Concordance sur carte réelle, date et preuve avant toute détection automatique |
| [Démarrage indépendant](docs/decisions/0016-v3-boot-policy-model.md) | 🧪 Proposition A/B, aucune disposition adoptée | Géométrie QSPI, taille du chargeur, vecteurs par emplacement | Deux images liées et vérifiées, reprise documentée, budget du chargeur démontré |
| [Mise à jour et récupération](tools/boot_model/README.md) | 🧪 Modèle hôte et tests de coupures | Images synthétiques, clés éphémères | Rejet des images invalides, essai unique puis retour ou récupération, mutations détectées |
| Validation des défaillances physiques | ⛔ Aucun essai destructif | Méthode de programmation, procédure relue et consentement ponctuel | Reprise après coupure et watchdog mesurés sur cible préparée |

## Jalons matériels (ordre strict, AGENTS.md)

1. ⏳ **Priorité** : notre firmware exécuté **en RAM** sur une vraie Lunii V3 ([ADR 0013](docs/decisions/0013-v3-development-target-ram-only.md), [0014](docs/decisions/0014-v3-only-active-target.md)) — bring-up et diagnostics `lunii-v3-*-ram` 🧪 compilés seulement ; outils et procédure prêts ([first-session.md](docs/development/first-session.md)), jamais exécutés. Appareil : `v3-a` (SWD repéré par continuité, console UART4 à localiser). Sonde ST-LINK à recevoir.
2. ⏳ Lire un MP3 depuis la carte SD de la V3 — pilotes SD (lecture seule), FatFs, DAC/DMA, ampli PAM8019 et `diag-mp3` 🧪 compilés seulement ; l'ampli n'est piloté que si le profil choisi correspond aux straps PD3/PD4.
3. ⏳ **Installation entièrement logicielle, accessible au grand public, si elle existe** — chantier de recherche indépendant ([docs/installation](docs/installation/README.md)) : USB, SD, Wi-Fi/OTA, récupération officielle. Aucune méthode connue (firmware signé ECDSA, RDP 1).

## Phase 0 — Étude de faisabilité

- ✅ Cloner et étudier les dépôts de référence (branches, commits, licences)
- ✅ Composants V2/V3 identifiés depuis les sources (statuts DOC/HYP)
- 🚧 Matrice GPIO : V2 et V3 au statut DOC-D (firmware officiel décompilé), à confirmer par mesure
- ✅ Comparaison des générations
- ✅ Inconnues listées (docs/hardware/legacy/lunii-v2/hardware.md, docs/hardware/lunii-v3/hardware.md)
- ✅ Méthodes de démarrage étudiées (docs/development/boot-methods.md)
- ✅ Procédures de sauvegarde/restauration documentées (non testées)
- ✅ Liste du matériel à acheter
- ⏳ Relevé physique des cartes (photos, révisions, points de test) — **manipulation**

## Migration vers la V3 (2026-12-16, ADR 0014)

- ✅ Tag `v2-final` sur le dernier état V2 ; code V2 retiré de `main` ; guide de reprise de la V2
- 🧪 Carte `lunii-v3` avec profils matériels par révision (ampli, chargeur), sélection explicite, vérification par straps ; détection automatique désactivée tant que non validée
- 🧪 Budget mémoire « RAM seule » : l'application complète tient en SRAM (SRAM1 170 464 / 176 128 octets, DTCM 39 104 / 45 056) — marge mince
- ✅ CI : V3 seulement, tests d'intégration Audiobookshelf, annulation des exécutions obsolètes
- ⏳ Relever PD3/PD4/PD0/PD1 sur `v3-a` (bring-up) et choisir son profil

## Phase 1 — Bring-up matériel (pilotes écrits pendant l'itération 3, portés sur la V3)

- 🧪 Independent RAM diagnostic firmwares (diag-input, diag-audio, diag-lcd, diag-sd, diag-mp3) and STM32F7 drivers (ol_clock, ol_amp, ol_audio_dac, ol_lcd_ili9341, ol_sdmmc) implemented and host-tested.

- 🧪 SDMMC2 read-only driver and FatFs integration with pure protocol helpers (ol_sd_proto) host-tested.

- 🧪 Bench session capture and diagnostics tested on the host. First on-device session remains pending ([checklist](docs/development/bench-checklist.md)).

- 🧪 Portable hardware driver helpers (ol_tone, ol_amp_seq, ol_ili9341_seq) host-tested.

- 🧪 Full application memory budgets checked on the cross-build ([measurements](docs/architecture/memory-budget.md)).

- ✅ Toolchain (ARM GNU 14.3, CMake, Ninja, OpenOCD)
- ✅ Firmware minimal compilable (RAM ; les images QSPI V2 sont retirées)
- ✅ Script d'édition de liens RAM + garde-fou d'adresses
- 🧪 Exécution depuis la RAM sans modifier la flash : outil prêt, **jamais exécuté**
- 🧪 Initialisation MCU (HSI, SysTick, FPU, VTOR) : compilée seulement
- 🧪 Logs UART4 : compilés seulement
- 🧪 Lecture des boutons/molette : brochage DOC-D, décodeur de molette 10 positions testé sur ordinateur, bring-up compilé seulement
- ⛔ Sauvegarde SWD complète : impossible sur la V3 (flash interne illisible sous RDP 1) ; sauvegarde QSPI/SD à décider
- 🧪 Initialiser l'écran (ILI9341 sur SPI4, brochage DOC-D) : pilote écrit et diag-lcd prêt
- 🧪 Afficher une image : rendu par bandes (mire barres, damier, texte) prêt en RAM
- 🧪 Lire la carte SD (SDMMC2 + FatFs lecture seule, diag-sd prêt en RAM)
- 🧪 Sortie audio (DAC PA4 + TIM6 + DMA1 S5, ampli PC4/PC5 : DOC-D) : pilote écrit et diag-audio prêt
- 🧪 Produire un signal sonore : générateur sinusoïdal 440 Hz borné (≤ 1/16) prêt en RAM
- 🧪 Lire un premier MP3 (décodeur minimp3 + DAC + ampli PAM8019 borné, diag-mp3 prêt en RAM)
- (V2, héritage) Modèle CRC du bootloader V2 et préparation de fa.bin : retirés de `main`, conservés sous le tag `v2-final`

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
- ⏳ Gestion de l'alimentation, batterie (ADC3_IN9), chargeur (selon profil), volume (ADC1_IN3), watchdog
- ⏳ Persistance des réglages

## Phase 3 — Spécificités V3 et installation

- ✅ Étude documentaire du bootloader et des protections (RDP 1, ECDSA)
- ⏳ Pistes d'installation logicielle (USB, SD, OTA, récupération officielle) — [docs/installation](docs/installation/README.md)
- ⏳ Transport SDIO (SDMMC1), protocole ESP-AT et service réseau derrière `ol_net.h` (firmware ESP32 d'origine conservé)
- ⏳ Ampli MAX9792, détection analogique du jack, NFC (I2C1)

## Phases 4–5

- 🧪 Portable Audiobookshelf catalogue, resumable downloads and offline progress replay (host simulation and ARM compilation).
- 🧪 Audiobookshelf integration test suite against a real Docker container (Audiobookshelf 2.39.0) with POSIX blocking TCP transport, API key lifecycle, download resumption, progress sync, and offline queue replay under network faults.

⏳ Audiobookshelf over the V3 ESP32 transport, profiles, offline-first application integration, Bluetooth. (V1: removed from the goals, ADR 0014.)
