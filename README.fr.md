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

> **État : rien n’a encore tourné sur une vraie Lunii.** La logique
> applicative est testée sur ordinateur ; les firmwares V3 compilent,
> mais aucun support matériel n’est annoncé comme fonctionnel sans
> validation expérimentale. La **V3 est la priorité et la seule cible
> activement développée** ([ADR 0014](docs/decisions/0014-v3-only-active-target.md)).
> Jalons, dans l’ordre : (1) notre code en RAM sur une V3,
> (2) lecture d’un MP3 depuis sa SD, (3) installation non invasive,
> entièrement logicielle et accessible au grand public, si possible.
> Cette installation est un objectif majeur, mais **aucune méthode n’est
> connue aujourd’hui** : le firmware principal V3 est signé ECDSA et le
> MCU est sous RDP 1 (DOC, [matériel V3](docs/hardware/lunii-v3/hardware.md)).
> Voir la [matrice de compatibilité](docs/hardware/lunii-v3/compatibility.md),
> la [recherche sur l’installation](docs/installation/README.md) et
> [ROADMAP.md](ROADMAP.md).

La V2 est une cible historique : ses travaux sont conservés au tag
`v2-final` et dans la [documentation héritée](docs/hardware/legacy/README.md).
La V1 ne fait plus partie des objectifs.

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
| `firmware/boards/lunii-v3/` | brochage V3, profils matériels et firmwares de diagnostic en RAM |
| `firmware/linker/` | scripts d’édition de liens (RAM uniquement) |
| `firmware/third_party/` | CMSIS, jsmn, minimp3 (versions épinglées) |
| `simulator/` | simulateurs terminal et graphique SDL2, rendu PPM et implémentations desktop des ports |
| `tools/` | import de livres audio, chargeur RAM et outils de banc |
| `tests/` | tests unitaires, d'intégration, fixtures |
| `docs/` | matériel, architecture, décisions (ADR), procédures |
| `references/` | dépôts de rétro-ingénierie clonés (hors Git) |
| `backups/` | sauvegardes d'appareils (hors Git) |

Les pilotes STM32 sont dans `firmware/drivers/stm32f7/`.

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
l’identification en **lecture seule** et l’**exécution en RAM**, avec
RDP 1 obligatoire. Aucun outil de sauvegarde V3 n’est disponible : la
flash interne est illisible sous RDP 1. Ne jamais modifier RDP ou les
option bytes, ni écrire en flash pendant une séance. Voir les
[limites de sauvegarde](docs/development/backup-restore.md) et la
[première séance](docs/development/first-session.md).

## Contribuer

Voir [CONTRIBUTING.md](CONTRIBUTING.md) (en anglais) et
[SECURITY.md](SECURITY.md). Les contributions sans matériel sont les
bienvenues : le simulateur permet de développer sans Lunii.

## Licence

Code d'OpenLunii : **GPL-3.0-only** ([LICENSE](LICENSE)). Dépendances
tierces : [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
OpenLunii est un projet indépendant, **non affilié à Lunii**. Il ne
distribue aucun firmware, contenu ou code propriétaire.
