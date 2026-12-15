# Lunii V2 — matériel

Révision connue : PCB sérigraphié **« 4MV02 »** (photo de Lunii_v3.RE).
La révision de **vos** cartes reste à relever
([first-hardware-steps](../../development/first-hardware-steps.md)).

Statuts : DOC, **DOC-D** (lu dans la décompilation du firmware officiel,
adresse citée ; comportement logiciel certain, raccordement électrique à
confirmer), EXP, HYP, INC — voir [../README.md](../README.md).
Sources DOC-D : archive Ghidra de Lunii.RE (commit 95ac487), programmes
A = firmware principal v2.22, S = secours v2.16, B = bootloader ; exploitation
décrite dans [ghidra-headless.md](../../reverse-engineering/ghidra-headless.md).
Aucun code n'est recopié : seuls registres, broches et valeurs.

## Composants

| Composant | Référence | Interface | Statut | Source |
|---|---|---|---|---|
| MCU | STM32F730Z8T6, LQFP144 | – | DOC | R1 HARDWARE.md ; photo |
| Quartz HSE | **25 MHz** (valeur utilisée par le firmware ; marquage du quartz à lire) | – | DOC-D | constante 25 000 000 (A), PLLM = 25 (A:900148d8, B:08005bf8) |
| Flash QSPI | Adesto AT25SF041 (512 Ko) | QUADSPI | DOC, DOC-D | FSIZE = 0x12 (B:080016e0) |
| Écran | 320×240, contrôleur de la famille **ILI9341** (probable) | SPI4 | DOC-D (séquence), HYP (référence exacte) | A:9000ed5c |
| NFC | ST25DV04K | I2C3 (PA8/PC9) | DOC, DOC-D | A:900147b0 |
| Ampli | PAM8019 | DAC canal 1 (PA4) | DOC (composant), DOC-D (commande) | R1 ; A:90010db4 |
| Chargeur | MCP73833 | – | DOC | R1 |
| Régulateur | AP7362 | – | DOC | R1 |
| Batterie | Li-ion 600 mAh 503040 | ADC3_IN9 (PF3) via pont commuté par PF2 | DOC-D | A:9000e230 |
| Carte SD | microSD | SDMMC2, 4 bits | DOC-D | A:90014da8 |

## Horloges (DOC-D, A:900148d8, B:08005bf8)

HSE 25 MHz → PLL : M = 25, N = 192, P = 2, Q = 4 → **SYSCLK = HCLK = 96 MHz**,
APB1 = APB2 = 48 MHz (timers 96 MHz), PLLQ = 48 MHz (USB/SDMMC),
latence flash 3. Fréquences physiques : HYP tant que le quartz n'est pas lu
(le firmware calcule le timer audio avec 96 MHz).

## Console

UART4, PA0 TX / PA1 RX en AF8, **115200 8N1**, sans contrôle de flux (DOC-D,
A:90015de8, B:08005cc8). Emplacement physique (pastilles J3 ?) : HYP.

## Entrées

| Entrée | Broche | Électrique | Statut |
|---|---|---|---|
| Maison | PA2 | actif bas, pas de pull interne, EXTI2 deux fronts ; aussi WKUP (réveil) | DOC-D (A:90013458, A:900145b8, B:0800143c) |
| Pause | PC1 | idem, EXTI1 | DOC-D |
| OK | PC13 | idem, EXTI13 | DOC-D |
| Molette | PD10, PD11, PD12, PD13 | 4 contacts actifs bas, pas de pull interne | DOC-D (A:900133e4) |
| Jack inséré | PA7 | actif haut, pull-up interne, EXTI7 | DOC-D (A:90013bf0) |
| USB présent | PA10 | actif **bas** | DOC-D (A:90013bf0, B:08005ed2) |
| Version matérielle | PD0..PD3 | 4 bits, PD0 = poids faible, pull-down | DOC-D (A:9001334c) |
| Volume (potentiomètre) | PA3 analogique ? | configuré en analogique ; lecture non établie en V2 | DOC-D (mode) / INC (usage) |

**Molette** (DOC-D, A:900133e4, A:9000e67c) : les 4 contacts forment un
**code absolu** après inversion : bit 0 = PD12, bit 1 = PD10, bit 2 = PD13,
bit 3 = PD11. Le logiciel officiel raisonne sur un **cycle de 10 positions**
(valeurs 0 à 9) : +1 modulo 10 = un cran dans un sens, −1 dans l'autre ; un
écart de 2 est ignoré ; un code n'est accepté qu'après plusieurs lectures
concordantes (jusqu'à 7) ; scrutation toutes les 10 ms. Géométrie mécanique
des contacts : INC. Notre décodeur : `firmware/app/input/ol_wheel.c`
(implémentation propre).

**Boutons** : anti-rebond par temporisation de 20 ms (DOC-D, A:9000e798).

## Écran (DOC-D, A:90014f3c, A:9000ed5c, A:9000eb44, A:9000eb8c)

| Élément | Valeur |
|---|---|
| Bus | SPI4 maître, une ligne de données (BIDIMODE), mots de 8 bits, CPOL = 0, CPHA = 0, MSB d'abord, NSS logiciel, prédiviseur /2 → SCK ≈ 24 MHz |
| SCK / MOSI | PE12 / PE14 (AF5) |
| CS | PE15, actif bas |
| D/C | PE11 (0 = commande, 1 = donnée) |
| RESET | PE13, actif bas (impulsion basse de 50 ms) |
| Transferts | synchrones (attente TXE), pas de DMA identifié ; rendu par blocs de 16 lignes en V3 |
| Pixel | RGB565, 2 octets, octet de poids fort d'abord (COLMOD = 0x55) |
| Rétroéclairage | PE9 = TIM1_CH1 (AF1), PWM1, PSC = 39, ARR = 99 → ≈ 24 kHz ; rapport cyclique 0..100 % → CCR1 = 99 × n / 100 |

Séquence d'initialisation observée (octets hexadécimaux, ordre d'émission ;
après reset matériel) : `01` (attente 50 ms) ; `CB 39 2C 00 34 02` ;
`CF 00 C1 30` ; `E8 85 00 78` ; `EA 00 00` ; `ED 64 03 12 81` ; `F7 20` ;
`C0 23` ; `C1 10` ; `C5 3E 28` ; `C7 86` ; `36 48` ; `3A 55` ; `B1 00 18` ;
`B6 08 82 27` ; `F2 00` ; `26 01` ; `E0` + 15 octets de gamma ; `E1` + 15
octets ; `11` (attente 50 ms) ; puis fenêtre `2A 00 00 01 3F` / `2B 00 00 00 EF`,
`2C` + données, `29`. Ces commandes (registres d'alimentation CB/CF/E8/EA/ED/F7)
sont caractéristiques de l'ILI9341 : notre pilote sera écrit d'après la
fiche technique de l'ILI9341 et vérifié sur l'appareil. MADCTL varie selon
le rendu (0x48 à l'init, 0x40 pour les aplats, 0x00 pour les images) :
orientation à établir expérimentalement.

Images d'origine : BMP 4 bits RLE avec palette de 16 couleurs, décodées
ligne par ligne (DOC-D, A:9000e280) — sans intérêt pour OpenLunii (format
propre, ADR 0007).

## Audio (DOC-D, A:900143bc, A:9001440c, A:90010db4, A:90010cac)

| Élément | Valeur |
|---|---|
| Sortie | DAC canal 1 = **PA4** ; PA5 (canal 2) configuré sans déclenchement |
| Registre | DHR12L1 (12 bits alignés à gauche, échantillons 16 bits non signés centrés sur 0x8000) |
| Déclenchement | TIM6 TRGO (mise à jour) ; PSC = 96 MHz / f / 10 − 1, ARR = 9 ; 32 kHz par défaut, reprogrammé selon le MP3 |
| DMA | DMA1 Stream 5, canal 7, mémoire → périphérique, 16 bits, priorité très haute, **double tampon** (DBM) |
| Tampons | 2 × 1536 échantillons (2 × 3072 octets) en SRAM ; complétés par 0x8000 (silence) si le décodeur est en retard |
| Volume | logiciel : gain 0..255 appliqué aux échantillons |
| Ampli PAM8019 | **PC4 = activation (1 = actif)**, **PC5 = sourdine (1 = muet)** ; séquence d'arrêt progressive pour éviter les « clocs » (PC4 haut, puis PC5 bas après ~32 ms) | DOC-D (niveaux) / HYP (noms des broches de l'ampli) |
| Haut-parleur / casque | **PB0** : 0 = haut-parleur (test AUDIO_SPEAKER), 1 = casque (AUDIO_JACK) | DOC-D (A:900138dc, A:900110fc) |

## Batterie et alimentation

| Élément | Valeur | Statut |
|---|---|---|
| Mesure | PF2 = 1 (active le pont), conversion ADC3_IN9 (PF3), 12 bits, 480 cycles, PF2 = 0 | DOC-D (A:9000e230, B:08005b5c) |
| Conversion | mV = 2 × raw × 3300 / 4095 (pont 1/2, référence 3,3 V) | DOC-D / HYP (valeurs des résistances) |
| Seuils | critique ≤ 3400 mV ; faible ≤ 3500 mV | DOC-D (A:9000f1e4) |
| Extinction | le firmware écrit 1 dans RTC_BKP0R puis reset ; le bootloader met alors le MCU en mode **STOP** (pas STANDBY) après avoir désactivé les périphériques et abaissé PC4 ; réveil par PA2/PC1/PC13 (WKUP), suivi d'un reset | DOC-D (A:9000f188, B:0800583c, B:0800146c) |
| Verrou d'alimentation général | aucun identifié ; le MCU reste alimenté en STOP | DOC-D (absence) / INC (électrique) |
| Chien de garde | **IWDG activé par le firmware principal** : PR = /256, RLR = 1000 → ≈ 8 s ; non activé par le bootloader | DOC-D (A:900148a8) |

Conséquences : un programme en RAM chargé après `reset halt` démarre sans
IWDG actif (le reset l'arrête si l'option IWDG_SW = 1, vérifiée par le
bring-up). Puisque l'extinction passe par STOP puis reset, le bit SBF n'est
jamais positionné : le bootloader chercherait `fa.bin` **à chaque allumage**
(HYP déduite, à vérifier).

## Stockage

| Élément | Valeur | Statut |
|---|---|---|
| SDMMC2 | CK = PD6, CMD = PD7 (AF11), D0..D3 = PG9..PG12 (AF11, D2 en AF10), pull-up sur CMD et D0..D3 ; bus 4 bits ; init à ~400 kHz (CLKDIV = 0x76) puis CLKDIV = 0 (~24 MHz) ; DMA2 Stream 0 (RX) et 5 (TX), canal 11 | DOC-D (A:90014da8, B:08002904) |
| Détection de carte | aucune (toujours « insérée ») | DOC-D (A:90014132) |
| QSPI | CLK = PB2 (AF9), NCS = PB6 (AF10), IO0 = PF8, IO1 = PF9 (AF10), IO2 = PE2 (AF9), IO3 = PF6 (AF9) ; prédiviseur 0 ; FSIZE = 0x12 (512 Ko) | DOC-D (B:0800693c) |
| QSPI en XIP | configurée **par le bootloader** juste avant le saut : commande 0xEB (quad I/O), adresse 24 bits sur 4 lignes, octet alternatif, 4 cycles fictifs, bit QE positionné si besoin | DOC-D (B:080065e0, B:0800667c) |

## USB

PB13 (VBUS, entrée), PB14/PB15 (DM/DP, AF12) : USB OTG HS avec PHY pleine
vitesse interne (stockage de masse). DOC-D (A:90015ed8).

## Divers

- NFC : I2C3, PA8 = SCL, PC9 = SDA (AF4, drain ouvert), TIMINGR = 0x20303E5D ;
  PC7 (sortie) et PC8 (interruption) probablement reliés au ST25DV. DOC-D.
- PE10 : sortie initialisée basse, fonction inconnue (LED ?). DOC-D / INC.
- Mode test d'usine : shell de commandes `VBAT?`, `BOUTONS_POUSSOIR`…
  activé via la puce NFC ; non utilisé.

## Observations sur la carte du mainteneur (2026-12-15, EXP)

Appareil « v2-a » (même unité que les observations USB ci-dessus). Photos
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
  ([../lunii-v3/hardware.md](../lunii-v3/hardware.md)), **cet appareil est très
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

## Inconnues restantes (à lever physiquement)

1. ~~Points SWD~~ (EXP, ci-dessus) ; emplacement de la console UART4 (HYP).
1. Modèle exact de l'appareil v2-a (V2 ou V3) et niveau RDP.
2. Marquage du quartz (confirmer 25 MHz).
3. Référence exacte de la dalle et orientation (MADCTL).
4. Usage de PA3 (volume) en V2 ; nature de la molette latérale.
5. Noms des broches PAM8019 reliées à PC4/PC5 (continuité).
6. Fonction de PE10.
7. Comportement réel de la mise à jour `fa.bin` (conditions, durée).

## Observations USB (EXP, 2026-12-15, appareil V2 du mainteneur, lecture seule)

Lunii V2 branchée en USB sur macOS, firmware d'origine, **volume monté en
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
