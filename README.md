# OpenLunii

Firmware alternatif libre pour les conteuses **Lunii « Ma Fabrique à
Histoires »**, qui les transforme en lecteurs de livres audio autonomes
pour enfants : bibliothèque locale, chapitres, reprise exacte après
extinction, minuterie, et à terme synchronisation avec un serveur
[Audiobookshelf](https://www.audiobookshelf.org/) (Lunii V3, Wi-Fi).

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

## Organisation

| Répertoire | Contenu |
|---|---|
| `firmware/app/` | logique applicative indépendante du matériel (lecteur, bibliothèque, progression, interface, entrées, décodage MP3) |
| `firmware/hal/` | interfaces (ports) vers le matériel |
| `firmware/bsp/stm32f7/` | démarrage, horloge, UART, GPIO (registres CMSIS) |
| `firmware/boards/lunii-v2/` | brochage V2 et firmware de bring-up |
| `firmware/linker/` | scripts d'édition de liens (RAM, QSPI) |
| `firmware/third_party/` | CMSIS, jsmn, minimp3 (versions épinglées) |
| `simulator/` | simulateur terminal et implémentations desktop des ports |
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

## Licence

À choisir (voir [ADR 0006](docs/decisions/0006-references-et-licences.md)).
Dépendances : CMSIS (Apache-2.0), jsmn (MIT), minimp3 (CC0).
