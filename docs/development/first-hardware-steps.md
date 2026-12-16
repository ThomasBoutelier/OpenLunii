# Premières manipulations physiques (Lunii V3)

But : exécuter notre code **en RAM** sur la V3 et cartographier les
entrées expérimentalement, sans écriture flash. La V3 est la seule cible
active ([ADR 0014](../decisions/0014-v3-only-active-target.md)) ; aucun
firmware OpenLunii n’a encore tourné sur appareil. Les résultats attendus
ne constituent pas une validation. Voir le parcours complet dans
[first-session.md](first-session.md).

> **Règles** : aucune commande d'effacement, d'écriture flash, de
> modification du niveau RDP, des option bytes ou de « connect under reset / mass erase »
> dans STM32CubeProgrammer ou autre. Ne jamais alimenter la carte par la
> sonde ET par l'USB/la batterie en même temps. En cas de doute, s'arrêter
> et documenter.

Appareil de développement : `v3-a`. Les outils exigent RDP 1 et ne
permettent que la RAM. La flash interne est illisible sous RDP 1 : pas
d’outil de sauvegarde V3, voir [backup-restore.md](backup-restore.md).
Ne jamais abaisser RDP : cela efface les données uniques de l’appareil.
RDP 2 est interdit.

## 0. Matériel à acheter

| Article | Usage | Indispensable | Ordre de prix |
|---|---|---|---|
| Sonde **ST-Link** (STLINK-V3MINIE officielle recommandée ; la compatibilité d’un clone ST-Link V2 avec ce banc reste à vérifier) | SWD : identification, chargement en RAM, débogage | Oui | 5–20 € |
| Adaptateur **USB-UART 3,3 V** (CP2102, FT232RL réglé sur 3,3 V, CH340 3,3 V) | console UART4 | **Non avec un STLINK-V3MINIE** (port série virtuel intégré) ; oui avec un clone ST-Link V2 | 5–10 € |
| Multimètre (continuité + tension) | identification des points de test | Oui | — |
| Tournevis **Torx T6** (DOC, R2 ; voir [matériel V3](../hardware/lunii-v3/hardware.md)), outils d'ouverture plastique | ouverture | Oui | 5–10 € |
| Fils dupont femelle + **pinces de test fines** (grabbers) ou pointes à ressort | connexion aux pastilles sans souder | Oui | 10 € |
| Barrette mâle au pas de 2,54 mm + fer à souder à pointe fine | connexion fiable aux points identifiés par continuité | Recommandé | — |
| Lecteur microSD + carte microSD de test | préparation des essais SD | Selon les essais | 10 € |
| Bracelet antistatique | protection ESD | Recommandé | 5 € |
| **Analyseur logique** 8 voies 24 MHz (compatible sigrok/PulseView) | écouter le bus SPI de l'écran et le DAC pendant que le firmware d'origine tourne → séquence d'init de l'écran sans rétro-ingénierie de code | Fortement recommandé (phase 1) | 10–15 € |
| Loupe ou microscope USB | lecture des références de composants | Utile | — |

## 1. Inventaire (sans ouvrir)

1. Étiqueter l’appareil (ex. `v3-a`) et photographier son étiquette.
   Garder numéro de série et photos d’identification hors Git.
2. Noter la version connue du firmware et son comportement d’origine.
   Ne pas lancer de mise à jour ni copier de firmware personnel sur la SD.
3. Les observations USB sur `v3-a` sont **EXP**, voir
   [matériel V3](../hardware/lunii-v3/hardware.md). Elles ne prouvent pas
   qu’OpenLunii peut s’installer par USB. Aucune méthode entièrement
   logicielle n’est connue ; voir la [recherche sur l’installation](../installation/README.md).

## 2. Ouverture et identification de la révision

1. Éteindre, débrancher l’USB, retirer la carte SD.
2. Ouvrir le boîtier (vis sous l'appareil). Ne pas tirer sur les nappes
   (écran) ni sur les fils de la batterie et du haut-parleur.
3. **Débrancher la batterie** (identifier son connecteur sur la carte) pour toute
   manipulation sans tension.
4. Photographier les deux faces de la carte en haute résolution, à plat.
   Relever la sérigraphie de révision et les références lisibles des puces
   (MCU, QSPI, ESP32, ampli, chargeur, régulateur, quartz). Sur `v3-a`,
   les marquages et l’en-tête SWD du verso sont documentés **EXP** dans
   [matériel V3](../hardware/lunii-v3/hardware.md).
5. Repérer l’en-tête **SWDIO / GND / SWCLK / 3V3** au verso.
   La console UART4 n’est pas encore localisée sur `v3-a` : ne pas
   confondre un trou d’alimentation avec une entrée UART. Identifier
   chaque point au multimètre avant tout branchement.

## 3. Identification des points (multimètre, batterie débranchée)

Mode continuité, entre chaque pastille candidate et les broches du MCU
(LQFP144 ; broche 1 = point dans un coin ; numérotation anti-horaire) :

| Signal | Broche MCU (LQFP144) | Source |
|---|---|---|
| PA13 / SWDIO | 105 | datasheet STM32F730, tableau des broches |
| PA14 / SWCLK | 109 | idem |
| NRST | 25 | idem |
| PA0 / UART4_TX | 34 | idem + R2 |
| PA1 / UART4_RX | 35 | idem + R2 |
| GND | n'importe quelle masse (blindage SD, borne – batterie) | |

Les numéros de broches sont **DOC** (datasheet STM32F730) ; le rôle UART4
est **DOC**, R2. La correspondance avec les pastilles de chaque carte
reste à mesurer.

Astuce : poser la pointe sur le **pied** de la broche, pas sur le boîtier.
Reporter les résultats dans
[matériel V3](../hardware/lunii-v3/hardware.md)
(statut EXP, date, appareil).

Puis, **batterie rebranchée et appareil allumé** : mesurer la tension entre
GND et chaque pastille identifiée. Attendu : ~3,3 V sur 3V3, ~3,3 V au repos
sur UART TX (niveau haut). **Si une pastille dépasse 3,6 V, ne rien y
brancher.**

## 4. Câblage

Après les mesures sous tension, éteindre la Lunii, débrancher l’USB et
la batterie avant de connecter ou déplacer les fils. Rebrancher la
batterie et alimenter la Lunii seulement après vérification du câblage.

### 4.1 Avec un STLINK-V3MINIE (recommandé)

Le STLINK-V3MINIE fournit à la fois le SWD et un **port série virtuel**
(VCP) : pas besoin d'adaptateur USB-UART. Son connecteur est un
**STDC14** (14 broches, pas de 1,27 mm) ; utiliser le câble plat fourni et
une petite carte d'adaptation STDC14 → broches 2,54 mm, ou des fils fins
soudés.

Brochage STDC14 côté sonde (manuel ST UM2910, tableau du connecteur CN4 —
**vérifier sur la révision du manuel en vigueur avant de câbler**) :

| Broche STDC14 | Signal sonde | Relier à (Lunii V3) | Remarque |
|---|---|---|---|
| 3 | **T_VCC** (entrée) | **3V3 de la Lunii** | **Obligatoire** : référence des translateurs de niveau. La sonde **n'alimente pas** la cible. |
| 4 | T_SWDIO | PA13 / SWDIO | |
| 5, 7 | GND | GND | relier au moins une masse |
| 6 | T_SWCLK | PA14 / SWCLK | |
| 12 | T_NRST | NRST | **ne pas câbler au début** (la configuration utilise `reset_config none`) |
| 13 | **T_VCP_RX** (sortie de la sonde) | **PA1 / UART4_RX** | la sonde émet vers la Lunii |
| 14 | **T_VCP_TX** (entrée de la sonde) | **PA0 / UART4_TX** | la Lunii émet vers la sonde |
| 1, 2, 8–11 | réservées / JTAG / SWO | rien | |

```
STLINK-V3MINIE (STDC14)        Lunii V3
 3  T_VCC     <──────────────  3V3   (mesure, la sonde n'alimente rien)
 4  T_SWDIO   ───────────────  SWDIO (PA13)
 6  T_SWCLK   ───────────────  SWCLK (PA14)
 5  GND       ───────────────  GND
13  T_VCP_RX  ───────────────> UART4_RX (PA1)
14  T_VCP_TX  <─────────────── UART4_TX (PA0)
```

Points d'attention :
- **Sans T_VCC, rien ne marche** : ni le SWD ni le port série (symptôme
  connu : ligne TX de la sonde bloquée à 0 V). T_VCC se branche sur le 3V3
  **mesuré** à l’étape 3, **jamais sur VBAT**, la batterie ni le 5 V USB.
- Les noms T_VCP_RX/T_VCP_TX sont donnés du point de vue **de la cible** :
  T_VCP_RX va sur le RX de la Lunii, T_VCP_TX sur son TX. Si la console
  reste muette, c'est la première chose à inverser.
- Sur macOS le port série apparaît comme `/dev/tty.usbmodemXXXX`
  (`ls /dev/tty.usbmodem*`).
- Mettre à jour le firmware de la sonde avec STM32CubeProgrammer avant la
  séance (opération sur la **sonde**, pas sur la Lunii).

### 4.2 Avec un clone ST-Link V2 + adaptateur USB-UART

```
ST-Link V2         Lunii V3                USB-UART (3,3 V)     Lunii V3
SWDIO  ─────────── SWDIO (PA13)            RX  ──────────────── TX (PA0)
SWCLK  ─────────── SWCLK (PA14)            TX  ──────────────── RX (PA1)
GND    ─────────── GND                     GND ──────────────── GND
3,3V : NE PAS CÂBLER (sur ces clones, la broche 3,3 V est une sortie)
```

Dans les deux cas, la Lunii est alimentée par sa batterie (ou son USB).
Fils courts (< 15 cm).

## 5. Console du firmware d'origine (lecture seule)

```sh
ls /dev/tty.usbmodem* /dev/tty.usbserial* /dev/tty.SLAB* 2>/dev/null
screen /dev/tty.usbmodemXXXX 115200       # quitter : Ctrl-A puis K
```

Allumer la Lunii : le journal V3 de R2 montre « [BOOTLOADER]Bootloader
v3.0 … Start Lunii firmware… », débit attendu **115200** (DOC, R2,
[matériel V3](../hardware/lunii-v3/hardware.md)). Si rien n’apparaît,
vérifier TX/RX, GND et le repérage de PA0/PA1 ; ne pas brancher de fils
sur des points incertains. Conserver le journal sous
`bench-results/<appareil>/` (hors Git). Sans console repérée, utiliser
le diagnostic LCD comme preuve visible selon [first-session.md](first-session.md).

## 6. Identification par SWD (lecture seule)

Lunii allumée normalement :

```sh
make bench-identify NAME=v3-a
```

Attendu : DEV_ID 0x452, FLASH_OPTCR lisible, **RDP niveau 1** ; taille
flash facultative, 64 Kio si lisible. Un octet RDP autre que 0xaa/0xcc
signifie niveau 1 ; RDP 0 et RDP 2 sont refusés. S’arrêter à tout refus,
ne modifier ni RDP ni les option bytes. La QSPI est informative uniquement.
Conserver le verdict, le JSON et le journal OpenOCD hors Git.

## 7. Premier code OpenLunii en RAM

```sh
make firmware
make bench-run NAME=v3-a FW=bringup   # identification puis confirmation v3:v3-a
make bench-console NAME=v3-a
```

Configurer explicitement `OL_V3_PROFILE` avec CMake avant l’essai
([toolchain.md](toolchain.md)) ; défaut `none` (rien de dépendant de la révision n'est piloté), liste dans
[ol_v3_profile.c](../../firmware/boards/lunii-v3/ol_v3_profile.c).
`make run-ram` charge aussi le bring-up V3, en RAM uniquement.

Attendu sur la console (pas encore observé) :

```
=== OpenLunii bring-up V3 (exécution en RAM) ===
profile: selected=... suggested-by-straps=... auto-detect=disabled ... PD3=... PD4=...
DBGMCU IDCODE : ... (DEV_ID 0x452, ...)
UID : ...
FLASH_OPTCR : ... -> RDP ... (niveau 1), IWDG logiciel
--- état des entrées ---
```

Conserver la ligne `profile:` : PD3/PD4 vérifient le choix explicite,
leur signification reste DOC-D, pas EXP ; détection automatique désactivée.
`diag-audio` et `diag-mp3` refusent de piloter l’ampli sur désaccord ou
straps instables ; les profils MAX9792 n’ont pas de séquence OpenLunii.
Ne pas contourner ces refus. Voir la
[compatibilité V3](../hardware/lunii-v3/compatibility.md).

Puis appuyer sur chaque bouton, tourner la molette lentement cran par cran
dans chaque sens, tourner le potentiomètre, brancher/débrancher USB et
casque : rechercher les changements d’entrées numériques (ex. `PD11 0 -> 1`).
Le volume et le jack V3 sont analogiques (DOC-D,
[matrice GPIO](../hardware/gpio-matrix.md)) : leur validation ne découle
pas de l’explorateur GPIO. Garder le journal brut hors Git et consigner
seulement les observations vérifiées (statut EXP, date et appareil).

Pour revenir au firmware d’origine : débrancher la sonde, éteindre/rallumer.
Vérifier que la Lunii fonctionne normalement : le retour est attendu, pas encore validé par une séance RAM.

Cas particuliers :
- **la Lunii s'éteint au `reset halt`** : HYP : il pourrait exister un verrou
  d'alimentation tenu par le firmware. Alimenter par l'USB pendant l'essai et
  noter l'observation ;
- **OpenOCD n'arrive pas à se connecter** : vérifier GND, inverser
  SWDIO/SWCLK, baisser `adapter speed` à 400 dans
  `tools/firmware-flash/openocd/lunii-swd.cfg` ;
- **aucun texte, mais OpenOCD a réussi** : la console n'est peut-être pas sur
  les pastilles attendues ; `reset halt` sous RDP 1 reste également HYP (ADR 0013) ; utiliser `arm-none-eabi-gdb` pour vérifier que le
  programme tourne (`info registers pc`) et le noter.

## 8. Écoute des bus (analyseur logique, optionnel)

Firmware d'origine en marche, sondes sur les broches PE2/PE4/PE5/PE6/
PE11–PE14 (SPI4 candidates) et PA4/PA5 (DAC) : vérifier les signaux dans la
[matrice GPIO](../hardware/gpio-matrix.md) (DOC-D), puis capturer le démarrage
(écran « Lunii ») avec PulseView. Cela donne les broches réelles et la
séquence d'initialisation de l'écran **sans désassembler le firmware**.

## Fin de l'étape : ce qu'il faut me rapporter

- photos des deux faces + références des puces ;
- correspondance des pastilles SWD et UART ;
- journal de la console d'origine et débit ;
- verdict et JSON d’identification SWD (hors Git) ;
- journal complet du bring-up avec les actions effectuées.
