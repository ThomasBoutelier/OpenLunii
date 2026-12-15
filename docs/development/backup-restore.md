# Sauvegarde et restauration

## Ce qu'il faut sauvegarder, par appareil

| Élément | Pourquoi | Méthode | Outil |
|---|---|---|---|
| Image complète de la carte SD | histoires, fichiers propres à l'appareil (`.md`, `.pi`, `.cfg`) | `dd` de la carte entière | manuel (voir first-hardware-steps §1) |
| Flash interne 64 Ko | bootloader + **SNU et clé propres à l'appareil** (0x0800C000…) | SWD, lecture | `make backup` |
| QSPI 512 Ko | firmware principal + firmware de secours | SWD, lecture (QSPI mappée par le bootloader) | `make backup` |
| OTP, UID | identification ; l'OTP peut contenir des données d'usine | SWD | `make backup` |
| Option bytes (registres) | état des protections | SWD | `make backup` |
| `fa.bin` officiel | restauration par la voie normale | Lunii.QT | manuel |
| Journal de la console | référence de comportement | UART | manuel |

**Un firmware officiel téléchargé n'est pas une sauvegarde intégrale** : il
ne contient ni le bootloader, ni le SNU, ni la clé de l'appareil, ni le
firmware de secours.

Stockage : `backups/<appareil>/<horodatage>/` (exclu de Git), plus une
copie hors de la machine. Ne jamais publier ces fichiers (données
personnelles et clés).

## Vérification d'intégrité

- deux lectures successives comparées octet par octet (fait par le script) ;
- SHA-256 dans `manifest.json` ;
- contrôles de vraisemblance (tables de vecteurs, QSPI non vide).

## Restauration (V2)

| Situation | Procédure | Statut |
|---|---|---|
| Firmware principal remplacé par un `fa.bin` personnel | `fa.bin` officiel à la racine de la SD, brancher l'USB, allumer | HYP fondée sur R1 ; **à tester sur appareil de test avant tout essai** |
| Firmware principal corrompu (CRC invalide) | automatique : le bootloader recopie le firmware de secours | DOC (R1) |
| QSPI entièrement corrompue | réécriture de la QSPI depuis la sauvegarde : nécessite un programme d'écriture QSPI en RAM (à développer, phase 1) | non disponible |
| Flash interne effacée | réécriture du `internal_flash.bin` sauvegardé par SWD (RDP 0) | non testé ; ne pas provoquer |

Aucune de ces restaurations n'est encore vérifiée expérimentalement.
