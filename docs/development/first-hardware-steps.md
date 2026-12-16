# Premières manipulations physiques (Lunii V2)

But : (1) sauvegarder tout ce qui est propre à l'appareil, (2) exécuter
notre code **en RAM**, sans rien écrire en flash, (3) cartographier les
entrées expérimentalement.

> **Règles** : aucune commande d'effacement, d'écriture flash, de
> modification des option bytes ou de « connect under reset / mass erase »
> dans STM32CubeProgrammer ou autre. Ne jamais alimenter la carte par la
> sonde ET par l'USB/la batterie en même temps. En cas de doute, s'arrêter
> et documenter.

Utiliser **une V2 de test** (idéalement un appareil « pièces détachées »)
pour la première fois.

## 0. Matériel à acheter

| Article | Usage | Indispensable | Ordre de prix |
|---|---|---|---|
| Sonde **ST-Link** (STLINK-V3MINIE officielle recommandée ; un clone ST-Link V2 fonctionne généralement) | SWD : sauvegarde, chargement en RAM, débogage | Oui | 5–20 € |
| Adaptateur **USB-UART 3,3 V** (CP2102, FT232RL réglé sur 3,3 V, CH340 3,3 V) | console UART4 | **Non avec un STLINK-V3MINIE** (port série virtuel intégré) ; oui avec un clone ST-Link V2 | 5–10 € |
| Multimètre (continuité + tension) | identification des points de test | Oui | — |
| Tournevis **Torx T6** (doc V3 ; à vérifier pour la V2), outils d'ouverture plastique | ouverture | Oui | 5–10 € |
| Fils dupont femelle + **pinces de test fines** (grabbers) ou pointes à ressort | connexion aux pastilles sans souder | Oui | 10 € |
| Barrette mâle au pas de 2,54 mm + fer à souder à pointe fine | connexion fiable sur J3/J10 (pastilles traversantes) | Recommandé | — |
| Lecteur microSD + 2 cartes microSD (≥ 8 Go) | image de la SD d'origine, cartes de test | Oui | 10 € |
| Bracelet antistatique | protection ESD | Recommandé | 5 € |
| **Analyseur logique** 8 voies 24 MHz (compatible sigrok/PulseView) | écouter le bus SPI de l'écran et le DAC pendant que le firmware d'origine tourne → séquence d'init de l'écran sans rétro-ingénierie de code | Fortement recommandé (phase 1) | 10–15 € |
| Loupe ou microscope USB | lecture des références de composants | Utile | — |

## 1. Inventaire (sans ouvrir)

Pour **chaque** appareil (V1, V2, V3, pièces) :
1. Étiqueter l'appareil (ex. `v2-a`, `v2-pieces`) et photographier
   l'étiquette (numéro de série).
2. Brancher en USB : la V2 apparaît comme stockage de masse. **Copier
   l'image complète de la carte SD** (pas seulement les fichiers) :
   ```sh
   diskutil list                                   # repérer /dev/diskN
   sudo dd if=/dev/rdiskN of=backups/v2-a/sd.img bs=4m
   shasum -a 256 backups/v2-a/sd.img > backups/v2-a/sd.img.sha256
   ```
   Les fichiers `.md`, `.pi`, `.cfg` à la racine sont propres à l'appareil.
3. Noter la version du firmware (Lunii.QT l'affiche, ou fichier `.md`).
4. Optionnel mais très utile : télécharger le `fa.bin` officiel de **cet**
   appareil avec Lunii.QT (menu « Get firmware », compte Lunii requis).
   C'est (a) le fichier de restauration, (b) la référence pour confirmer
   l'algorithme CRC (`tools/firmware-flash/lunii_fw_v2.py analyze`).

## 2. Ouverture et identification de la révision

1. Éteindre, retirer la carte SD.
2. Ouvrir le boîtier (vis sous l'appareil). Ne pas tirer sur les nappes
   (écran) ni sur les fils de la batterie et du haut-parleur.
3. **Débrancher la batterie** (connecteur J1, 2 broches) pour toute
   manipulation sans tension.
4. Photographier les deux faces de la carte en haute résolution, à plat.
   Relever : sérigraphie de révision (« 4MV02 » sur la carte documentée),
   références lisibles des puces (MCU, flash « 25SF041 », NFC, ampli,
   chargeur, régulateur, quartz).
5. Repérer **J3** (3 pastilles près du MCU) et **J10** (7 pastilles près du
   lecteur SD). Sur la V3, J3 = console UART4 et un en-tête 7 broches =
   JTAG ; même empreinte sur la V2, **à confirmer** :

## 3. Identification des points (multimètre, batterie débranchée)

Mode continuité, entre chaque pastille de J10/J3 et les broches du MCU
(LQFP144 ; broche 1 = point dans un coin ; numérotation anti-horaire) :

| Signal | Broche MCU (LQFP144) | Source |
|---|---|---|
| PA13 / SWDIO | 105 | datasheet STM32F730, tableau des broches |
| PA14 / SWCLK | 109 | idem |
| NRST | 25 | idem |
| PA0 / UART4_TX | 34 | idem + R2 |
| PA1 / UART4_RX | 35 | idem + R2 |
| GND | n'importe quelle masse (blindage SD, borne – batterie) | |

Astuce : poser la pointe sur le **pied** de la broche, pas sur le boîtier.
Reporter les résultats dans
[docs/hardware/legacy/lunii-v2/hardware.md](../hardware/legacy/lunii-v2/hardware.md)
(statut EXP, date, appareil).

Puis, **batterie rebranchée et appareil allumé** : mesurer la tension entre
GND et chaque pastille identifiée. Attendu : ~3,3 V sur 3V3, ~3,3 V au repos
sur UART TX (niveau haut). **Si une pastille dépasse 3,6 V, ne rien y
brancher.**

## 4. Câblage

### 4.1 Avec un STLINK-V3MINIE (recommandé)

Le STLINK-V3MINIE fournit à la fois le SWD et un **port série virtuel**
(VCP) : pas besoin d'adaptateur USB-UART. Son connecteur est un
**STDC14** (14 broches, pas de 1,27 mm) ; utiliser le câble plat fourni et
une petite carte d'adaptation STDC14 → broches 2,54 mm, ou des fils fins
soudés.

Brochage STDC14 côté sonde (manuel ST UM2910, tableau du connecteur CN4 —
**vérifier sur la révision du manuel en vigueur avant de câbler**) :

| Broche STDC14 | Signal sonde | Relier à (Lunii V2) | Remarque |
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
STLINK-V3MINIE (STDC14)        Lunii V2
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
  **mesuré** à l'étape 3, jamais sur la batterie ni sur le 5 V USB.
- Les noms T_VCP_RX/T_VCP_TX sont donnés du point de vue **de la cible** :
  T_VCP_RX va sur le RX de la Lunii, T_VCP_TX sur son TX. Si la console
  reste muette, c'est la première chose à inverser.
- Sur macOS le port série apparaît comme `/dev/tty.usbmodemXXXX`
  (`ls /dev/tty.usbmodem*`).
- Mettre à jour le firmware de la sonde avec STM32CubeProgrammer avant la
  séance (opération sur la **sonde**, pas sur la Lunii).

### 4.2 Avec un clone ST-Link V2 + adaptateur USB-UART

```
ST-Link V2         Lunii V2                USB-UART (3,3 V)     Lunii V2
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

Allumer la Lunii : le bootloader V2 affiche notamment « Lunii bootloader »,
« check for firmware update… » puis « Start Lunii firmware… » (chaînes lues
dans le bootloader, DOC-D). Débit attendu **115200 8N1** (DOC-D). Si rien
n'apparaît : inverser TX/RX, vérifier GND, puis seulement essayer d'autres
débits. Copier le journal dans `backups/<appareil>/console-boot.log`.

## 6. Sauvegarde complète par SWD (lecture seule)

Lunii allumée **normalement** (firmware d'origine démarré), SD insérée :

```sh
make backup NAME=v2-a
```

Le script lit deux fois la flash interne (64 Ko), l'OTP, l'UID et la QSPI
(512 Ko), compare les deux passes, écrit `manifest.json` (SHA-256) et
affiche le niveau RDP et le mode de l'IWDG. Résultats attendus :
- `RDP 0xaa (niveau 0)` ; **si ce n'est pas le cas, s'arrêter** et le noter ;
- tables de vecteurs « ok » ;
- deux passes identiques.

Copier `backups/v2-a/` sur un second support hors du dépôt.

## 7. Premier code OpenLunii en RAM

```sh
make firmware          # vérifie aussi que l'image est 100 % en RAM
make run-ram           # reset halt + chargement RAM + lancement
screen /dev/tty.usbserial-XXXX 115200
```

Attendu sur la console :

```
=== OpenLunii bring-up V2 (exécution en RAM) ===
DBGMCU IDCODE : 0x10006452 (DEV_ID 0x452, ...)
UID : ...
FLASH_OPTCR : ... -> RDP 0xaa (niveau 0), IWDG logiciel
--- état des entrées ---
```

Puis appuyer sur chaque bouton, tourner la molette lentement cran par cran
dans chaque sens, tourner le potentiomètre, brancher/débrancher USB et
casque : chaque changement s'affiche (`PD11 0 -> 1`). Recopier le journal
dans `docs/hardware/gpio-matrix.md` (statut EXP).

Pour revenir au firmware d'origine : débrancher la sonde, éteindre/rallumer
(ou appuyer sur reset). Vérifier que la Lunii fonctionne normalement.

Cas particuliers :
- **la Lunii s'éteint au `reset halt`** : il existe probablement un verrou
  d'alimentation tenu par le firmware. Alimenter par l'USB pendant l'essai et
  noter l'observation ;
- **OpenOCD n'arrive pas à se connecter** : vérifier GND, inverser
  SWDIO/SWCLK, baisser `adapter speed` à 400 dans
  `tools/firmware-flash/openocd/lunii-swd.cfg` ;
- **aucun texte, mais OpenOCD a réussi** : la console n'est peut-être pas sur
  PA0/PA1 en V2 ; utiliser `arm-none-eabi-gdb` pour vérifier que le
  programme tourne (`info registers pc`) et le noter.

## 8. Écoute des bus (analyseur logique, optionnel)

Firmware d'origine en marche, sondes sur les broches PE2/PE4/PE5/PE6/
PE11–PE14 (SPI4 candidates) et PA4/PA5 (DAC) : capturer le démarrage
(écran « Lunii ») avec PulseView. Cela donne les broches réelles et la
séquence d'initialisation de l'écran **sans désassembler le firmware**.

## Fin de l'étape : ce qu'il faut me rapporter

- photos des deux faces + références des puces ;
- correspondance des pastilles J3/J10 ;
- journal de la console d'origine et débit ;
- `manifest.json` de la sauvegarde (pas les binaires) ;
- journal complet du bring-up avec les actions effectuées.
