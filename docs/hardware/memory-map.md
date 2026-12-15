# Cartographie mémoire et chaîne de démarrage

## STM32F730 (DOC : RM0431, en-tête CMSIS `stm32f730xx.h`)

| Région | Adresse | Taille |
|---|---|---|
| ITCM RAM | 0x00000000 | 16 Ko |
| Flash interne (AXI) | 0x08000000 | 64 Ko (4 secteurs de 16 Ko) |
| OTP | 0x1FF07800 | 528 octets |
| UID 96 bits | 0x1FF07A10 | 12 octets |
| Taille flash | 0x1FF07A22 | 2 octets |
| DTCM RAM | 0x20000000 | 64 Ko |
| SRAM1 | 0x20010000 | 176 Ko |
| SRAM2 | 0x2003C000 | 16 Ko |
| QSPI mappée | 0x90000000 | jusqu'à 256 Mo |
| Registres FLASH (OPTCR) | 0x40023C14 | RDP = bits 15:8 (0xAA = niveau 0, 0xCC = niveau 2) |

## Lunii V2 (DOC : R1 ANALYSIS.md « Memory layout », « Bootloader Firmware »)

| Zone | Adresse | Contenu |
|---|---|---|
| Bootloader | 0x08000000 | flash interne ; FatFs, CRC, QSPI, UART4 |
| SNU | 0x0800C000–0x0800C007 | numéro de série (propre à l'appareil) |
| Données chiffrées ? | 0x0800C008–0x0800C088 | dont une clé (propre à l'appareil) |
| Firmware principal (v2.22) | 0x90000000–0x9003FFFF | 256 Ko, mis à jour par `fa.bin` |
| Mot « CRC offset » | 0x90000400 | 4 octets |
| Firmware de secours (v2.16) | 0x90040000–0x9007FFFF | 256 Ko, non mis à jour |

### Démarrage V2 (DOC : R1)

1. Init FPU, RCC, GPIO F/C/A/D, ADC3, UART4, CRC, QSPI.
2. Batterie critique → arrêt.
3. **Si l'USB est branché** : monte la SD, cherche `fa.bin`, vérifie son CRC,
   efface et écrit la zone principale, supprime `fa.bin`.
4. Vérifie le CRC du firmware principal.
5. En cas d'échec : vérifie le CRC du secours et **recopie le secours dans la
   zone principale** ; en cas d'échec, boucle infinie.
6. Saute au firmware principal (XIP QSPI).

Conséquences pour OpenLunii :

- **Réversibilité** : tant que le bootloader (flash interne) et le
  firmware de secours sont intacts, un `fa.bin` officiel posé sur la SD avec
  l'USB branché restaure le firmware d'origine (HYP raisonnable, **à
  vérifier une fois** avant tout essai de firmware personnel).
- Un firmware personnel au CRC invalide serait remplacé par le secours au
  démarrage suivant (DOC, étape 5) : échec « sûr ».
- Un firmware personnel au CRC valide mais défaillant (plantage) resterait en
  place, mais la mise à jour (étape 3) est faite par le bootloader **avant**
  de le lancer : la restauration par `fa.bin` officiel reste possible.
- Notre firmware ne doit **jamais** écrire dans la flash interne ni dans la
  moitié « secours » de la QSPI.

## Lunii V3 (DOC : R2 ANALYSIS_v3.md)

| Zone | Adresse | Contenu |
|---|---|---|
| Bootloader v3.0 | 0x08000000–0x0800BDFF | 47 Ko |
| Données d'appareil | 0x0800BE00–0x0800BE9A | clé/IV AES, SNU, AP Wi-Fi, rétroéclairage |
| Firmware principal | 0x90000000–0x900FFFFF | 1 Mo |
| Firmware de secours | 0x90100000–0x901FFFFF | 1 Mo |
| Mot à 0x90000400 | | pointeur vers la fin du firmware |

Vérification : SHA-256 + ECDSA secp256r1 (clé publique dans le bootloader),
RDP niveau 1.
