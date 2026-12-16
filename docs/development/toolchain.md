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
make sim SD=/Volumes/LUNII   # sur une carte de test (écrit system/progress.*)
```

## Organisation des builds

- `CMakeLists.txt` (racine) : build **hôte** — bibliothèque `openlunii_app`,
  ports desktop, tests, simulateur. Warnings stricts + `-Werror`,
  sanitizers activés par défaut (`-DOL_SANITIZE=OFF` pour les désactiver).
- `firmware/CMakeLists.txt` : build **cible** avec
  `cmake/arm-none-eabi.cmake`. Produit :
  - `build/firmware/lunii-v3-bringup-ram.elf` : bring-up en RAM (`make run-ram`) ;
  - `build/firmware/lunii-v3-diag-{input,lcd,audio,sd,mp3}-ram.elf` : diagnostics indépendants en RAM ;
  - `build/firmware/lunii-v3-app-sizecheck.elf` : mesure de l’application complète en RAM, **ne jamais charger sur appareil** ;
  - `libopenlunii_app_target.a` : logique applicative Cortex-M7 et rapport `app-size`.
- Après chaque édition de liens : `scripts/check_elf_regions.py` vérifie les
  plages d'adresses chargées (garde-fou contre une écriture flash
  accidentelle).

## Dépendances tierces

Vendorisées dans `firmware/third_party/` par `scripts/fetch-third-party.sh`
(révisions épinglées, licences copiées) : CMSIS core et device F7, jsmn,
minimp3. Pas de STM32 HAL à ce stade (ADR 0003).

## Profil matériel V3

La V3 est la seule cible active ([ADR 0014](../decisions/0014-v3-only-active-target.md)).
Choisir explicitement le profil avec CMake, avant `make firmware` :

```sh
cmake -S firmware -B build/firmware -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/arm-none-eabi.cmake" \
  -DOL_V3_PROFILE=v3-pam8019-mcp73833
make firmware
```

Profils définis dans
[ol_v3_profile.c](../../firmware/boards/lunii-v3/ol_v3_profile.c) :
`none` (défaut : rien de dépendant de la révision n'est piloté, les diagnostics ampli refusent de s'exécuter), `v3-pam8019-mcp73833`, `v3-pam8019-bq25170`,
`v3-max9792-mcp73833`, `v3-max9792-bq25170`.
La table décrit les combinaisons prévues par le firmware officiel
(DOC-D), pas des révisions toutes observées (INC).

Le bring-up affiche la ligne `profile:` (PD3/PD4). Les straps vérifient
le choix ; leur signification reste à confirmer expérimentalement et
la détection automatique est désactivée. `diag-audio` et `diag-mp3`
refusent de piloter l’ampli sur désaccord ou straps instables ; aucun
pilotage MAX9792 n’est disponible. Ne jamais contourner un refus.

Les outils de banc et le chargeur exigent **RDP 1**, sans sélection de
cible ; la confirmation reste `v3:<nom>`. Aucun firmware OpenLunii n’a
encore tourné sur appareil : compilation et simulation ne valident pas
le matériel. Voir la [première séance](first-session.md) et la
[compatibilité V3](../hardware/lunii-v3/compatibility.md).

## Mesures actuelles (Cortex-M7, -Os)

L’image de mesure utilise
[stm32f730_ram_app.ld](../../firmware/linker/stm32f730_ram_app.ld) et le
[budget V3 RAM](../../firmware/budget/lunii-v3-ram.json). Code et données
résident en RAM, sans budget QSPI ni double démarrage (retiré par ADR 0014).

| Région | Utilisé (octets) | Limite (octets) | Marge avant limite |
|---|---:|---:|---:|
| SRAM1 (code compris) | 170 464 | 176 128 | 5 664 |
| DTCM | 39 104 | 45 056 | 5 952 |
| SRAM2 | 0 | 14 336 | 14 336 |

La marge SRAM1 est faible et suivie comme un blocage d’intégration.
Détails, réservations et limites de ces mesures :
[budget mémoire](../architecture/memory-budget.md).
