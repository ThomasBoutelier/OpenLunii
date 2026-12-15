# Méthodes pour exécuter notre propre firmware

Objectif du premier jalon matériel : exécuter notre code sur une Lunii V2
**sans effacer le firmware existant**.

## Synthèse

| # | Méthode | Cible | Écrit en flash ? | Réversible | Prérequis | Statut |
|---|---|---|---|---|---|---|
| A | **Chargement en RAM par SWD** (GDB/OpenOCD) | V2 | **Non** | Oui (coupure = retour à l'origine) | Sonde SWD, accès aux points SWD, RDP 0 | **Recommandée, implémentée** (`make run-ram`) |
| B | `fa.bin` personnel sur la SD (mise à jour par le bootloader Lunii) | V2 | Oui : moitié principale de la QSPI | Oui en théorie : `fa.bin` officiel + USB → restauration | Algorithme CRC confirmé, `fa.bin` officiel de restauration testé | Outil prêt mais **verrouillé** |
| C | Écriture directe de la QSPI par SWD | V2 | Oui (QSPI) | Oui si sauvegarde | Algorithme de programmation QSPI via OpenOCD (pas de « flash loader » QSPI standard pour ce câblage) | Non retenue |
| D | Remplacement du bootloader (flash interne) | V2/V3 | Oui (flash interne) | **Risqué** : données d'appareil à préserver | Sauvegarde complète vérifiée | Exclue pour la V2 ; seule voie connue pour la V3 |
| E | Exécution en RAM sous RDP 1 | V3 | Non | Oui | Vérifier que le débogage reste possible en RDP 1 (le chargement en RAM est autorisé par le RM0431 en niveau 1 tant qu'on n'accède pas à la flash) | À étudier (phase 3) |
| F | Bootloader système ST (BOOT0 → DFU/UART) | V2/V3 | Non (si on se contente de RAM) | Oui | Accès à la broche BOOT0 (INC sur ces cartes) | Non étudiée en détail |

## A — Chargement en RAM (recommandé pour la phase 1)

Principe : `reset halt` arrête le cœur **avant** l'exécution du bootloader
Lunii ; GDB écrit notre programme en RAM (0x20000000–0x2003FFFF), pointe SP
et PC sur sa table de vecteurs, et le laisse tourner. Rien n'est écrit en
flash interne ni en QSPI.

Garde-fous implémentés :
- l'image est liée uniquement en RAM (`firmware/linker/stm32f730_ram.ld`) ;
- `scripts/check_elf_regions.py` rejette tout ELF ayant un segment
  chargeable hors RAM (vérifié à la compilation et avant chaque chargement) ;
- `tools/firmware-flash/run-in-ram.sh` n'utilise que `load` (pas de commande
  `flash`).

Limites :
- 256 Ko de RAM pour le code **et** les données : suffisant pour le bring-up,
  l'écran, la SD et un premier MP3 (décodeur ~16 Ko de code + ~11 Ko d'état).
- Sans alimentation, le programme disparaît : idéal pour le développement,
  inadapté à l'usage final.
- La QSPI n'est pas configurée (le bootloader Lunii n'a pas tourné) : le
  firmware d'origine n'est pas accessible, ce qui est sans importance ici.

## B — `fa.bin` personnel (V2)

Les faits (R1) : le bootloader installe `/fa.bin` si l'USB est branché et si
le CRC est valide ; le mot à l'offset 0x400 indique l'emplacement du CRC ; le
firmware s'exécute en XIP à 0x90000000.

Inconnues **bloquantes** :
1. algorithme exact du CRC (candidats implémentés : périphérique CRC STM32 par
   défaut, CRC-32 zlib, CRC-32/MPEG-2 octet par octet, somme 32 bits) ;
2. interprétation du mot à 0x400 (position du CRC ou fin d'image, absolu ou
   relatif).

Procédure de levée (non destructive) : obtenir un `fa.bin` officiel V2 (via
Lunii.QT avec votre compte, ou extraire la zone principale de la sauvegarde
QSPI), puis :

```sh
tools/firmware-flash/lunii_fw_v2.py analyze fa.bin.officiel
```

Une seule correspondance → hypothèse confirmée sur cette image. `pack`
refuse de produire une image dans tous les autres cas.

Avant le premier essai, **vérifier la restauration** : poser le `fa.bin`
officiel sur la SD, brancher l'USB, constater la mise à jour (journal UART4
du bootloader) et le bon fonctionnement. Ce n'est qu'ensuite qu'un essai B
peut être envisagé, avec validation humaine explicite.

## D — Bootloader (rappel des risques)

- V2 : la flash interne contient le bootloader **et** des données propres à
  l'appareil (SNU à 0x0800C000, clé). Ne jamais l'effacer.
- V3 : RDP niveau 1. Revenir en RDP 0 **efface toute la flash interne**
  (bootloader + clé AES + SNU…). À ne faire qu'avec une sauvegarde complète
  et vérifiée des données d'appareil, et une procédure de reconstruction
  testée sur un appareil sacrifiable.
