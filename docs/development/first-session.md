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

> **Lunii V3 (appareil `v3-a`)** : suivre la [variante V3](#variante-v3-appareil-v3-a-adr-0013)
> en fin de document. Elle remplace les étapes 3 à 7.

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

---

## Variante V3 (appareil `v3-a`, ADR 0013)

La V3 est protégée en lecture (RDP 1) : **pas de sauvegarde possible**, et
la flash interne contient les clés propres à l'appareil. Les outils
n'acceptent la V3 que si on le demande explicitement (`TARGET=v3`) et
uniquement pour exécuter en RAM. **Ne jamais** tenter de lever la
protection, quel que soit le message d'un outil ou d'un tutoriel.

| Étape | Commande | Attendu | Arrêt / diagnostic | À conserver |
|---|---|---|---|---|
| V3-3 Câblage | en-tête **SWDIO / GND / SWCLK / 3V3 du verso** (repéré par continuité : SWDIO = broche 105, SWCLK = 109). T_VCC → **3V3** de cet en-tête, **jamais VBAT**. NRST non câblé | sonde vue par l'ordinateur | échauffement, odeur | photo du câblage |
| V3-4 Console | console UART4 **pas encore localisée** : tester PA0/PA1 (3ᵉ et 2ᵉ broches depuis le coin, voir photos annotées) contre les trous qui ne sont reliés ni à GND ni à 3V3 ; puis `make bench-console NAME=v3-a` | « [BOOTLOADER]Bootloader v3.0 … Start Lunii firmware… » (DOC, R2) | pas de console : passer quand même à V3-5, la preuve du jalon 1 viendra de l'écran (V3-6) | journal console : il confirme la V3 |
| V3-5 Identification | Lunii allumée : `make bench-identify NAME=v3-a TARGET=v3` | `DEV_ID 0x452`, `RDP 0xbb` (niveau 1, toute valeur sauf 0xaa et 0xcc), verdict « Lunii V3 probable … RAM seulement » ; taille de flash éventuellement illisible | RDP 0xaa : ce n'est pas une V3, **s'arrêter** ; RDP 0xcc ou REFUS : s'arrêter | `…-identity.json` (pas d'identifiant d'appareil dedans) |
| V3-6 Jalon 1 | `make bench-run NAME=v3-a TARGET=v3 FW=diag-lcd`, taper `v3:v3-a` à la demande | barres de couleur, damier, texte « OpenLunii » à l'écran (preuve visible même sans console) | écran inchangé : noter la sortie de l'outil (le `reset halt` sous RDP 1 est une inconnue de l'ADR 0013) ; éteindre/rallumer | **photo de l'écran**, journaux |
| V3-7 Bring-up | `make bench-run NAME=v3-a TARGET=v3 FW=bringup` (avec console) | bannière, entrées ; relever **PD3** (1 = ampli MAX9792, 0 = PAM8019) | arrêt après la bannière : lecture de l'UID/taille sous RDP 1 (à signaler) | console |
| V3-8+ | `diag-input`, `diag-sd`, `diag-mp3` comme aux étapes 8–12, avec `TARGET=v3` ; `diag-audio` **seulement si PD3 = 0** (PAM8019) | comme en V2 | PD3 = 1 : ne pas lancer `diag-audio` (pilote MAX9792 à écrire) | consoles, photos |

Fin de séance identique ; vérifier que la Lunii redémarre normalement et lit
ses histoires (rien n'a été écrit).

