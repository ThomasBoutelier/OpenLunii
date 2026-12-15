# OpenLunii

*[English](README.md)*

**La plateforme audio libre pour les enfants.** Un firmware libre,
communautaire et modulaire pour les conteuses **Lunii « Ma Fabrique à
Histoires »**, dans l'esprit de Rockbox : réutiliser tout le matériel
existant, fonctionner hors ligne, rester simple pour les enfants, laisser
les parents maîtriser les contenus, sans télémétrie.

Première application : un lecteur de livres audio (bibliothèque locale,
chapitres, reprise exacte après extinction, minuterie). Suivront podcasts,
musique, bruits blancs, et la synchronisation avec un serveur
[Audiobookshelf](https://www.audiobookshelf.org/).

> **État : phase 0/1 — rien n'a encore tourné sur une vraie Lunii.**
> La logique applicative est écrite et testée sur ordinateur ; le premier
> firmware de bring-up V2 compile mais n'a pas encore été essayé sur le
> matériel.

Projet indépendant, sans lien avec Lunii. Il ne reproduit ni les histoires
interactives, ni leur format chiffré, ni les services en ligne de Lunii.

## Démarrage rapide

```sh
make toolchain   # toolchain ARM locale dans .toolchain/ (une fois)
make test        # tests C (ASan/UBSan) + Python
make firmware    # firmwares STM32 (build/firmware/)
make sim         # simulateur en terminal sur une carte SD d'exemple
```

Importer un livre audio vers une carte SD (ou un répertoire) :

```sh
tools/audiobook-converter/ol_convert.py mon-livre.m4b --sd /Volumes/SDCARD
make sim SD=/Volumes/SDCARD
```

## Simulateur graphique SDL2

`make sim-gui` affiche la carte de fixtures. Pour écouter deux livres de
démonstration, utiliser FFmpeg et SDL2 installés sur l’hôte.

```sh
make demo-sd
make sim-gui SD=build/demo-sd
```

| Commande | Effet |
|---|---|
| ← / → | Tourner la molette |
| Entrée / Espace / H ou Échap | OK / Pause / Maison |
| + / − | Régler le volume |
| B | Signaler une batterie faible et sauvegarder |
| X / S | Simuler une coupure et redémarrer / sauvegarder et éteindre |
| F | Basculer l’horloge de l’application entre ×1 et ×20 |
| Q | Quitter |

Les trois boutons et les deux côtés de la molette acceptent les clics.
Maintenir un bouton 800 ms déclenche son appui long. L’accélération agit
sur la minuterie et les échéances de sauvegarde. Le son et les appuis
suivent le temps réel. La progression se trouve dans `system/progress.a`
et `system/progress.b` sur la carte choisie.

```sh
build/host/openlunii_sim_gui build/demo-sd --mute --frames 2 --screenshot build/ecran.ppm
build/host/openlunii_render build/demo-sd player build/lecteur.ppm
```

Le rendu PPM autonome accepte `library`, `player`, `chapters` et
`settings`. Seul le simulateur graphique nécessite SDL2.

## Organisation

| Répertoire | Contenu |
|---|---|
| `firmware/app/` | logique applicative indépendante du matériel (lecteur, bibliothèque, progression, interface, entrées, décodage MP3) |
| `firmware/hal/` | interfaces (ports) vers le matériel |
| `firmware/bsp/stm32f7/` | démarrage, horloge, UART, GPIO (registres CMSIS) |
| `firmware/boards/lunii-v2/` | brochage V2 et firmware de bring-up |
| `firmware/linker/` | scripts d'édition de liens (RAM, QSPI) |
| `firmware/third_party/` | CMSIS, jsmn, minimp3 (versions épinglées) |
| `simulator/` | simulateurs terminal et graphique SDL2, rendu PPM et implémentations desktop des ports |
| `tools/` | import de livres audio, sauvegarde et images firmware |
| `tests/` | tests unitaires, d'intégration, fixtures |
| `docs/` | matériel, architecture, décisions (ADR), procédures |
| `references/` | dépôts de rétro-ingénierie clonés (hors Git) |
| `backups/` | sauvegardes d'appareils (hors Git) |

Répertoires prévus mais encore vides (non suivis) : `firmware/drivers/`,
`esp32/`, `shared/protocol/`, `tests/hardware/`.

## Documentation

- [AGENTS.md](AGENTS.md) — contexte, conventions, règles de sécurité
- [ROADMAP.md](ROADMAP.md) — avancement réel
- [Matériel](docs/hardware/README.md) — composants, [GPIO](docs/hardware/gpio-matrix.md), [mémoire](docs/hardware/memory-map.md)
- [Méthodes de démarrage](docs/development/boot-methods.md)
- [Premières manipulations physiques](docs/development/first-hardware-steps.md)
- [Architecture](docs/architecture/overview.md) — [format SD](docs/architecture/storage-format.md), [navigation](docs/architecture/ui-navigation.md)
- [Décisions](docs/decisions/README.md)

## Sécurité du matériel

Aucun script de ce dépôt n'efface, ne programme la flash ni ne modifie les
protections d'un appareil. Les seules opérations matérielles fournies sont
la **lecture** (sauvegarde) et l'**exécution en RAM**. Voir AGENTS.md.

## Contribuer

Voir [CONTRIBUTING.md](CONTRIBUTING.md) (en anglais) et
[SECURITY.md](SECURITY.md). Les contributions sans matériel sont les
bienvenues : le simulateur permet de développer sans Lunii.

## Licence

Code d'OpenLunii : **GPL-3.0-only** ([LICENSE](LICENSE)). Dépendances
tierces : [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
OpenLunii est un projet indépendant, **non affilié à Lunii**. Il ne
distribue aucun firmware, contenu ou code propriétaire.
