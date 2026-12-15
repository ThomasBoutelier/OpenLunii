# Première séance matérielle : de la Lunii fermée au premier firmware en RAM

Procédure minimale, à suivre dans l'ordre. Chaque étape indique la
**commande**, le **résultat attendu**, les **conditions d'arrêt**, les
**diagnostics** possibles et les **données à conserver**.

Règles valables pour toute la séance :
- **Aucune écriture en flash, aucune modification des option bytes ni du
  niveau RDP.** Les outils le refusent ; ne contourner aucun refus.
- En cas de doute : débrancher la sonde, éteindre la Lunii, noter, s'arrêter.
- Tout est rangé sous `bench-results/<appareil>/<horodatage>/` et
  `backups/<appareil>/` (hors Git). Noter chaque geste physique avec
  `python3 tools/bench/session.py --name v2-a note "texte"`.
- Un firmware chargé en RAM disparaît à la coupure d'alimentation : éteindre
  puis rallumer la Lunii la remet **toujours** dans son état d'origine.

Matériel : STLINK-V3MINIE (+ câble STDC14), multimètre, fils fins, tournevis
adapté, bracelet antistatique conseillé. Voir
[first-hardware-steps.md](first-hardware-steps.md) pour l'ouverture et le
repérage des pastilles.

---

## Étape 0 — Préparation sur l'ordinateur (Lunii non branchée)

| | |
|---|---|
| Commande | `make toolchain && make test && make firmware` puis `openocd --version` |
| Attendu | toutes les suites de tests réussies ; `build/firmware/` contient `lunii-v2-bringup-ram.elf` et `lunii-v2-diag-{input,lcd,audio,sd,mp3}-ram.elf` ; OpenOCD ≥ 0.12 |
| Arrêt | un test échoue, ou un ELF manque |
| Diagnostics | relancer `make firmware` et lire la première erreur ; `brew install open-ocd` si OpenOCD manque |
| À conserver | rien |

Mettre à jour le firmware **de la sonde** avec STM32CubeProgrammer (opération
sur la sonde uniquement).

## Étape 1 — Ouvrir la Lunii et photographier

| | |
|---|---|
| Commande | aucune ; suivre [first-hardware-steps.md §2](first-hardware-steps.md) |
| Attendu | carte accessible, batterie identifiée |
| Arrêt | nappe ou connecteur fragile qui résiste : ne pas forcer |
| Diagnostics | — |
| À conserver | photos recto/verso nettes (`bench-results/v2-a/photos/`), marquages des puces, révision de la carte |

**Débrancher la batterie** pendant le repérage et les soudures.

## Étape 2 — Repérer et mesurer les pastilles

| | |
|---|---|
| Commande | multimètre, [first-hardware-steps.md §3](first-hardware-steps.md) |
| Attendu | continuité vers PA13 (SWDIO), PA14 (SWCLK), PA0 (UART4_TX), PA1 (UART4_RX), GND ; puis, batterie rebranchée et Lunii allumée : ~3,3 V sur 3V3 et sur UART4_TX au repos |
| Arrêt | **une pastille dépasse 3,6 V** : ne rien y brancher |
| Diagnostics | TX à 0 V au repos : mauvaise pastille ou Lunii en veille |
| À conserver | tableau pastille → signal → tension (statut EXP) dans `docs/hardware/lunii-v2/hardware.md` |

## Étape 3 — Câbler le STLINK-V3MINIE

| | |
|---|---|
| Commande | câblage de [first-hardware-steps.md §4.1](first-hardware-steps.md) : **T_VCC → 3V3**, SWDIO, SWCLK, GND, T_VCP_RX → PA1, T_VCP_TX → PA0 ; **NRST non câblé** |
| Attendu | sonde reconnue par l'ordinateur ; `ls /dev/tty.usbmodem*` affiche un port |
| Arrêt | échauffement, odeur, LED de la Lunii qui s'éteint au branchement |
| Diagnostics | aucun port série : câble USB de charge seule, ou sonde à mettre à jour |
| À conserver | photo du câblage |

## Étape 4 — Écouter la console du firmware d'origine

| | |
|---|---|
| Commande | `make bench-console NAME=v2-a`, puis allumer la Lunii ; quitter par Ctrl-C |
| Attendu | lignes lisibles à 115200 bauds, dont « Lunii bootloader », « check for firmware update… », « Start Lunii firmware… » (DOC-D) |
| Arrêt | aucune ligne après 3 essais : ne pas passer au SWD avant d'avoir compris |
| Diagnostics | rien : inverser T_VCP_RX/T_VCP_TX, vérifier T_VCC et GND ; caractères illisibles : débit faux (rester à 115200 d'abord) |
| À conserver | le journal `…-console.log` (preuve EXP du débit et des messages) |

## Étape 5 — Identifier le MCU par SWD (lecture seule)

| | |
|---|---|
| Commande | Lunii allumée : `make bench-identify NAME=v2-a` |
| Attendu | `DEV_ID 0x452`, flash 64 Kio, `RDP 0xAA (niveau 0)`, verdict **OK** ; QSPI mappée si le firmware d'origine tourne |
| Arrêt | verdict **REFUS** (autre MCU, RDP ≠ 0, registre illisible) : **s'arrêter**, ne rien tenter d'autre |
| Diagnostics | « non connecté » : SWDIO/SWCLK inversés, T_VCC absent, fils trop longs (< 15 cm), baisser `adapter speed` à 480 dans `lunii-swd.cfg` |
| À conserver | `…-identity.json` et le journal OpenOCD |

## Étape 6 — Sauvegarde complète (lecture seule)

| | |
|---|---|
| Commande | Lunii allumée normalement, SD insérée : `make backup NAME=v2-a` puis `python3 tools/firmware-backup/backup_manifest.py --check backups/v2-a` |
| Attendu | deux passes identiques, `manifest.json` avec `complete: true`, CRC des deux moitiés QSPI valides, **pas** de fichier `INCOMPLETE` |
| Arrêt | `INCOMPLETE` présent, passes différentes, CRC QSPI invalide : refaire une fois ; si l'échec persiste, s'arrêter et conserver les journaux |
| Diagnostics | QSPI non lue : la Lunii n'avait pas démarré son firmware (attendre l'écran d'accueil) |
| À conserver | **tout `backups/v2-a/`**, copié sur un second support hors du dépôt avant de continuer |

Sans sauvegarde complète vérifiée, **ne pas aller plus loin**.

## Étape 7 — Premier firmware OpenLunii en RAM (jalon 1)

| | |
|---|---|
| Commande | `make bench-run NAME=v2-a FW=bringup` (confirmer le nom de l'appareil quand l'outil le demande), puis `make bench-console NAME=v2-a` |
| Attendu | « === OpenLunii bring-up V2 (exécution en RAM) === », IDCODE 0x452, état des entrées ; touches `h` (aide), `v` (entrées) répondent |
| Arrêt | l'outil refuse le chargement : lire la raison, ne pas forcer |
| Diagnostics | rien sur la console : le cœur est peut-être arrêté (relancer `make bench-run`) ; texte illisible : horloge différente de HSI 16 MHz (à signaler) |
| À conserver | console, `…-identity.json`, rapport `make bench-report NAME=v2-a` |

**Jalon 1 atteint** si la bannière s'affiche. Éteindre puis rallumer la Lunii :
le firmware d'origine doit redémarrer normalement.

## Étapes 8 à 12 — Diagnostics indépendants

Chacun se lance avec `make bench-run NAME=v2-a FW=<diag>` puis
`make bench-console NAME=v2-a`. Entre deux diagnostics, éteindre et rallumer
la Lunii. Les messages attendus sont détaillés dans
[drivers.md](../hardware/lunii-v2/drivers.md) §6.

| Étape | FW | Attendu (PASS) | Arrêt / diagnostic | À conserver |
|---|---|---|---|---|
| 8 | `diag-input` | version matérielle lue ; chaque bouton, cran de molette (±1), jack et USB affiché | aucun changement : brochage DOC-D faux → noter la broche qui bouge (`v`) | console + tableau bouton → broche (EXP) |
| 9 | `diag-lcd` | barres de couleur, damier, texte « OpenLunii » ; débits SPI | écran blanc : rétroéclairage seul OK, init ILI9341 à revoir ; couleurs inversées : bit BGR de MADCTL | console + **photo de l'écran** |
| 10 | `diag-audio` | après appui OK : 2 s de 440 Hz **faible** sur le haut-parleur (ou casque si branché) | aucun son : noter l'état PC4/PC5/PB0 ; claquement fort : arrêter, couper l'alimentation | console + ressenti (volume, claquement) |
| 11 | `diag-sd` | type de carte (SDHC), capacité ≈ 8 Go, liste de la racine (`.content`, `.md`, `.pi`, `version`…), CRC et débit d'un fichier | erreur d'init : noter l'étape (CMD8, ACMD41…) ; la carte n'est **jamais** écrite | console |
| 12 | `diag-mp3` | lecture 10 s d'un MP3 à volume faible ; fréquence d'échantillonnage, temps de décodage, sous-alimentations du tampon | nécessite un MP3 de test sur la SD (copie par USB avec le firmware d'origine, **décision du mainteneur**) | console |

**Jalon 2 atteint** quand `diag-mp3` joue le fichier sans sous-alimentation.

## Fin de séance

| | |
|---|---|
| Commande | `make bench-report NAME=v2-a` ; débrancher la sonde ; éteindre/rallumer la Lunii |
| Attendu | rapport Markdown dans `bench-results/v2-a/<horodatage>/report.md` ; la Lunii fonctionne comme avant (histoires lisibles) |
| Arrêt | — |
| Diagnostics | si la Lunii ne redémarre pas normalement : recharger la batterie, débrancher/rebrancher la batterie ; aucune écriture n'ayant eu lieu, le firmware d'origine est intact |
| À conserver | rapport, journaux, photos ; mettre à jour ROADMAP (validation : date, appareil, journal) et `hardware.md` (faits EXP) |
