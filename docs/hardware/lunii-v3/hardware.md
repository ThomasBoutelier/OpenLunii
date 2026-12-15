# Lunii V3 — matériel

PCB sérigraphié « V3.0 / H0-EALUN-KMD02 » sur la photo de R2
(`resources/pictures/v3/Board.jpg`). Ouverture : vis Torx n°6 (DOC, R2).

## Composants

| Composant | Référence | Statut | Source |
|---|---|---|---|
| MCU | STM32F730Z8T6 | DOC | R2 HARDWARE_v3.md, photo MCU.jpg |
| Flash QSPI | Adesto AT25SF161 (2 Mo) | DOC | photo adesto_25SF161B.jpg |
| Wi-Fi/BLE | ESP32-MINI-1, flash 4 Mo, ESP-IDF v5.0-beta1, partitions OTA + `at_customize` (firmware ESP-AT) | DOC | log de démarrage UART ESP (R2 HARDWARE_v3.md) |
| NFC | ST25DV04K | DOC | photo ST25DV.jpg |
| Ampli | PAM8019 **ou** MAX9792 (identifiés à l'exécution) | DOC | chaînes « Audio amplifier identification », « PAM8019 », « MAX9792 » dans `fa.bin.plain` 3.1.2 |
| Chargeur | MCP73833 **ou** BQ25170 (identifiés à l'exécution) | DOC | chaîne « Charger identification » ; R2 « To be checked » |
| Régulateur | AP7362 | HYP | R2 « To be checked » |
| SD | microSD, SDMMC2 | DOC | log bootloader |

Les variantes d'ampli et de chargeur impliquent **plusieurs révisions de
carte V3** : relever la révision et les références de **chaque** appareil.

## Interfaces

| Interface | Détails | Statut |
|---|---|---|
| SWD | En-tête sérigraphié SWDIO / GND / SWCLK / 3V3 (face arrière) | DOC (photo JTAG_SWD.png) |
| JTAG | En-tête 7 broches 3V3, JTCK, GND, JTMS, JTRST, JTDO, JTDI | DOC (même photo) |
| UART4 MCU | PA0 TX (broche 34), PA1 RX (broche 35), en-tête J3 ; console du bootloader | DOC (photo UART_MCU.png + log) |
| UART8 ESP | PE0 RX (141), PE1 TX (142) : console de l'ESP32 | DOC (photo UART_ESP.png + log) |
| Lien de données STM32↔ESP32 | **SDIO** + commandes AT (ESP-AT) | DOC (chaînes « ESP32 Booted and SDIO ready », « CMD52/CMD53 », « from sdio rx buffer ») — contredit l'hypothèse initiale « UART » du cahier des charges |

## Sécurité du démarrage (V3)

| Élément | Statut | Source |
|---|---|---|
| RDP niveau 1 (lecture flash interne bloquée par le débogueur) | DOC | R2 README |
| Firmware principal vérifié par SHA-256 + signature **ECDSA secp256r1** | DOC | R2 ANALYSIS_v3.md « Upgrade steps », CIPHERING_v3.md |
| Mise à jour `fa.bin` chiffrée AES-CBC | DOC | R2 |
| Pas d'anti-retour de version | DOC | R2 README |
| Bootloader sans vérification de signature : réalisé par l'auteur de R2 (TODO « New bootloader without FW signature ✅ ») mais **non publié** ; son installation exige de reprogrammer la flash interne, donc de passer RDP 1 → 0, ce qui **efface toute la flash interne** (bootloader + données propres à l'appareil 0x0800BE00–0x0800BE9A : clé AES, SNU…) | DOC (R2) / conséquence : DOC (RM0431) |

Conséquence : **la V3 ne peut pas exécuter de code tiers sans une
manipulation risquée**. Pistes à étudier en phase 3 (aucune n'est validée) :
chargement en RAM par SWD (le niveau RDP 1 autorise le débogage tant qu'on
n'accède pas à la flash : à vérifier), sauvegarde préalable des données
d'appareil (comment les lire sous RDP 1 ? R2 les a obtenues, méthode à
étudier), remplacement du bootloader.

## Données propres à l'appareil (flash interne, R2 ANALYSIS_v3.md)

| Adresse | Taille | Contenu |
|---|---|---|
| 0x0800BE00 | 0x10 | Clé AES de l'appareil |
| 0x0800BE10 | 0x10 | IV AES |
| 0x0800BE20 | 0x18 | SNU (numéro de série) |
| 0x0800BE48 | 0x10 | SSID du point d'accès Wi-Fi |
| 0x0800BE58 | 0x40 | Mot de passe du point d'accès |
| 0x0800BE98 | 0x02 | Niveau max de rétroéclairage |

Ces données sont **uniques par appareil** et irrécupérables si effacées.

## Compléments issus de la décompilation (DOC-D, firmware 3.1.2 et bootloader 3.0)

| Élément | V3 | Différence avec V2 |
|---|---|---|
| Horloges | HSE 25 MHz, SYSCLK 96 MHz (mêmes réglages PLL) | aucune |
| NFC | **I2C1** : PB8 = SCL, PB7 = SDA ; interruption PC6 | V2 : I2C3 PA8/PC9, interruption PC8 |
| ESP32 | **SDMMC1** : PC8..PC11 = D0..D3, PC12 = CK, PD2 = CMD (AF12) ; UART8 PE0/PE1 = console ESP à 115200 | absent |
| Ampli | PD3 : 1 = MAX9792 (commande PB0/PB1), 0 = PAM8019 (PB0, PC4, PC5 comme en V2) | variantes |
| Chargeur | PD4 : 1 = BQ25170, 0 = MCP73833 | variantes |
| Jack | mesure analogique : ADC2_IN7 (PA7) présence, ADC2_IN6 (PA6) retrait | V2 : PA7 numérique |
| Volume | ADC1_IN3 (PA3), échelle inversée 0..255, minimum 10 | V2 : usage de PA3 non établi |
| USB | PB13 actif haut (le bootloader teste encore PA10) | V2 : PA10 actif bas |
| Révision | PD0/PD1, et ADC3_IN12 (PC2) sur certaines variantes | V2 : PD0..PD3 |
| QSPI | le bootloader déclare FSIZE = 0x15 (4 Mo) alors que la puce fait 2 Mo ; lecture mappée en 1-1-4 (0x6B) | V2 : FSIZE 0x12, 1-4-4 (0xEB) |
| Démarrage | vérification `FW_checkHash` + signature, secours à l'offset 0x100000 | V2 : CRC-32 |

## Appareil v3-a du mainteneur (2026-12-15, EXP)

Appareil « v3-a » (même unité que les observations USB ci-dessous ; d'abord nommé « v2-a » par erreur). Photos
conservées hors dépôt (elles portent des codes d'identification).

- Sérigraphie : « V3.0 H0-EALUN-KMD02 », « 4MV02 », « B04 » ; prise USB-C.
- **Module ESP32-MINI-1 présent.** D'après [../README.md](../README.md), c'est la
  marque de la V3 : le modèle exact de cet appareil (V2 ou V3) est **INC**
  tant que la console du bootloader (« Bootloader vX ») ou la lecture des
  option bytes (RDP) n'ont pas tranché. Si c'est une V3 : RDP 1, la flash
  interne n'est pas lisible par SWD ; ne jamais passer en RDP 0.
- MCU STM32F730Z8T6 (LQFP144), marquage lu sur la photo.
- Flash QSPI marquée **25SF161B** (16 Mbit = 2 Mio), lue par le mainteneur :
  c'est la flash de la V3 selon Lunii_v3.RE (la V2 documentée a une 25SF041).
  Avec l'ESP32 et la sérigraphie identique à la carte V3 de R2
  (la carte de R2 ci-dessus), **cet appareil est très
  probablement une V3** (trois indices concordants, EXP). Confirmation
  définitive : bannière du bootloader ou lecture RDP par SWD.
- Points étiquetés au verso : en-tête « SWDIO / GND / SWCLK / 3V3 » ; paires
  « 3V3 / GND » et « VBAT / GND » ; J10 (7 trous traversants) étiqueté
  « 3V3 / JTCK / GND / JTMS / JTRST / JTDO / JTDI » (carré = 3V3).
- Continuité mesurée (batterie débranchée) : SWDIO ↔ J10 JTMS ↔ broche 105
  (PA13) ; SWCLK ↔ J10 JTCK ↔ broche 109 (PA14). **EXP** : ce sont bien les
  lignes SWD du STM32.
- Console UART4 (PA0 = broche 34, PA1 = 35) : **pas encore localisée**. Les
  bips relevés sur les groupes de trous candidats l'ont été avec les broches
  31 à 33 qui, d'après la séquence ST (PC3, VDD, VSSA, VREF+, VDDA, PA0),
  sont des alimentations analogiques (VSSA, VREF+, VDDA) : ces trous sont
  probablement des masses / 3V3 (HYP). Le groupe de 3 trous près de « B04 »
  et SW3 correspond à la console de l'ESP32 (UART8) d'après Lunii_v3.RE.

### Observations USB (EXP, 2026-12-15, appareil v3-a du mainteneur, lecture seule)

Lunii (v3-a, d'abord prise pour une V2) branchée en USB sur macOS, firmware d'origine, **volume monté en
lecture seule** (`diskutil mount readOnly`), aucune écriture. Les données
propres à l'appareil (numéro de série USB, contenu de `.md`) ne sont pas
reproduites ici.

| Élément | Observation | Statut |
|---|---|---|
| Identifiants USB | VID `0x0483` (STMicroelectronics), PID `0xA341`, bcdDevice `0x0200`, produit « Lunii » | EXP (concorde avec STUdio : `LibUsbDetectionHelper`) |
| Classe USB | stockage de masse : classe 8, sous-classe 6 (SCSI transparent), protocole 0x50 (Bulk-Only) ; inquiry « STM » / « Product » | EXP |
| Carte SD | 8 Go (15 730 688 secteurs de 512 o), table MBR, une partition **FAT32** nommée `LUNII`, clusters de **32 Kio** | EXP |
| Montage automatique | macOS n'a **pas** monté le volume de lui-même lors de ce branchement | EXP (une fois) |
| Fichiers macOS | `.Spotlight-V100`, `.fseventsd`, `._*` déjà présents (branchements antérieurs) : le firmware d'origine les tolère | EXP |
| Arborescence | racine : `.md` (identité de l'appareil, 112 o), `.pi` (index des packs), `.cfg` (42 o), `.content/<8 hex>/` (un dossier par pack : `bt li ni nm ri rf/ sf/`), `version`, `etc/`, `uplugged` | EXP |
| Fichier `version` | texte « 2023-06-14 14:51 UTC » | EXP (signification exacte : INC) |

Conséquences pour OpenLunii :
- FatFs doit gérer FAT32 avec clusters de 32 Kio et noms 8.3 (les dossiers de packs sont en
  majuscules hexadécimales) ; l'exFAT reste utile pour les cartes SDXC de remplacement.
- Une carte SDHC de 8 Go implique l'adressage par bloc (CCS = 1) dans le pilote SDMMC.
- Le firmware d'origine expose la SD en USB : c'est la voie d'installation de `fa.bin` sans
  démontage (ADR 0012) et de dépôt d'un MP3 de test pour `diag-mp3` (écriture = action
  explicite du mainteneur).
