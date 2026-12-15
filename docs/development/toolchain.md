# Environnement de développement

## Prérequis (macOS, vérifié le 2026-12-15 sur macOS 26.6, Apple Silicon)

| Outil | Version testée | Installation |
|---|---|---|
| CMake | 4.5.1 | `brew install cmake` |
| Ninja | 1.13.2 | `brew install ninja` |
| OpenOCD | 0.12.0 | `brew install open-ocd` |
| stlink (st-info, st-flash) | 1.9.0 | `brew install stlink` (diagnostic uniquement : **ne pas utiliser st-flash**) |
| ARM GNU Toolchain | 14.3.Rel1 | `make toolchain` → `.toolchain/` (téléchargement officiel ARM, SHA-256 vérifié, sans sudo) |
| Python | ≥ 3.9 (testé 3.13) | système |
| FFmpeg / FFprobe | 9.0.1 | `brew install ffmpeg` |
| Compilateur hôte | Apple clang 21 | Xcode CLT |

Linux x86_64 : même chose avec `apt`, `make toolchain` gère cet hôte.

## Commandes

```sh
make toolchain        # une fois
make test             # tests C (ASan/UBSan) + Python
make firmware         # build/firmware/*.elf, *.bin, *.map
make sim              # simulateur terminal sur tests/fixtures/sdcard
make sim SD=/Volumes/LUNII   # sur une vraie carte (lecture ; écrit system/progress.*)
```

## Organisation des builds

- `CMakeLists.txt` (racine) : build **hôte** — bibliothèque `openlunii_app`,
  ports desktop, tests, simulateur. Warnings stricts + `-Werror`,
  sanitizers activés par défaut (`-DOL_SANITIZE=OFF` pour les désactiver).
- `firmware/CMakeLists.txt` : build **cible** avec
  `cmake/arm-none-eabi.cmake`. Produit :
  - `lunii-v2-bringup-ram.elf` : à charger en RAM (`make run-ram`) ;
  - `lunii-v2-bringup-qspi.elf/.bin` : expérimental (fa.bin), ne pas installer ;
  - `libopenlunii_app_target.a` : la logique applicative compilée pour
    Cortex-M7, avec rapport de taille (`app-size`).
- Après chaque édition de liens : `scripts/check_elf_regions.py` vérifie les
  plages d'adresses chargées (garde-fou contre une écriture flash
  accidentelle).

## Dépendances tierces

Vendorisées dans `firmware/third_party/` par `scripts/fetch-third-party.sh`
(révisions épinglées, licences copiées) : CMSIS core et device F7, jsmn,
minimp3. Pas de STM32 HAL à ce stade (ADR 0003).

## Mesures actuelles (Cortex-M7, -Os)

| Élément | Flash | RAM |
|---|---|---|
| Bring-up V2 complet | ~6,0 Ko | ~8,6 Ko (dont 8 Ko de pile) |
| Logique applicative complète (`openlunii_app_target`) | ~24 Ko | 17 Ko statiques (jetons JSON) + instance `ol_app_t` 51 Ko (bibliothèque 10 Ko, tampon JSON + livre de travail 26 Ko, livre courant 9,5 Ko, progression 5,7 Ko) |
| dont minimp3 | ~16 Ko | `ol_mp3_t` 11 Ko (état minimp3 6,7 Ko + tampon 4 Ko) |
| **Total RAM applicative prévue** | | **~79 Ko / 256 Ko**, hors tampons audio et écran |
