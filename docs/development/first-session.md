# Première séance matérielle V3 : de la Lunii fermée au premier firmware en RAM

Pour la première preuve, suivre le [guide du banc V3](v3-bench-readiness.md)
avec le programme [hello en RAM](hello-ram.md) et la liaison en réception seule.
Le présent guide décrit la séance de diagnostic étendue, après cette preuve.
Ne pas lancer les diagnostics d’écran avant validation électrique de PE9. Chaque étape indique la
**commande**, le **résultat attendu**, les **conditions d'arrêt**, les
**diagnostics** possibles et les **données à conserver**.

Règles valables pour toute la séance :

- **Aucune écriture en flash, aucune modification des option bytes ni du
  niveau RDP.** Les outils le refusent ; ne contourner aucun refus.
- En cas de doute : débrancher la sonde, éteindre la Lunii, noter, s'arrêter.
- Tout est rangé sous `bench-results/<appareil>/<horodatage>/` (hors Git). Noter chaque geste physique avec
  `python3 tools/bench/session.py --name v3-a note "texte"`.
- Un firmware chargé en RAM disparaît à la coupure d’alimentation. Le retour
  au firmware d’origine est attendu, mais doit être vérifié après chaque essai.

La V3 est la seule cible active ([ADR 0014](../decisions/0014-v3-only-active-target.md)).
Les outils imposent **RDP 1 et RAM uniquement**. Aucun firmware OpenLunii
n’a encore tourné sur appareil : les résultats ci-dessous sont attendus,
pas validés. Sous RDP 1, la flash interne et ses données uniques ne sont
pas sauvegardables par SWD ; voir [backup-restore.md](backup-restore.md).
Ne jamais tenter de lever la protection, même si un outil le propose.

Matériel : STLINK-V3MINIE (+ câble STDC14), multimètre, fils fins, tournevis
adapté, bracelet antistatique conseillé. Voir
[first-hardware-steps.md](first-hardware-steps.md) pour l'ouverture et le
repérage des pastilles.

---

## Étape 0 — Préparation sur l'ordinateur (Lunii non branchée)

| | |
|---|---|
| Commande | `make toolchain && make test && make firmware` puis `openocd --version` |
| Attendu | toutes les suites de tests réussies ; `build/firmware/` contient `lunii-v3-bringup-ram.elf` et `lunii-v3-diag-{input,lcd,audio,sd,mp3}-ram.elf` ; OpenOCD ≥ 0.12 |
| Arrêt | un test échoue, ou un ELF manque |
| Diagnostics | relancer `make firmware` et lire la première erreur ; `brew install open-ocd` si OpenOCD manque |
| À conserver | rien |

Choisir explicitement le profil avec `cmake -DOL_V3_PROFILE=<nom>` dans la
configuration firmware ; voir la commande complète dans
[toolchain.md](toolchain.md). Le défaut `none` ne pilote rien qui dépende de la
révision : les diagnostics ampli refusent de s’exécuter tant qu’aucun profil
n’est choisi. La liste est dans
[ol_v3_profile.c](../../firmware/boards/lunii-v3/ol_v3_profile.c).

Mettre à jour le firmware **de la sonde** avec STM32CubeProgrammer (opération
sur la sonde uniquement).

## Étape 1 — Ouvrir la Lunii et photographier

| | |
|---|---|
| Commande | aucune ; suivre [first-hardware-steps.md §2](first-hardware-steps.md) |
| Attendu | carte accessible, batterie identifiée |
| Arrêt | nappe ou connecteur fragile qui résiste : ne pas forcer |
| Diagnostics | — |
| À conserver | photos recto/verso nettes (`bench-results/v3-a/photos/`), marquages des puces, révision de la carte |

**Éteindre, débrancher l’USB et la batterie** pendant le repérage et les soudures.

## Étape 2 — Repérer et mesurer les pastilles

| | |
|---|---|
| Commande | multimètre, [first-hardware-steps.md §3](first-hardware-steps.md) |
| Attendu | continuité vers PA13 (SWDIO), PA14 (SWCLK), GND ; repérer PA0 (UART4_TX) et PA1 (UART4_RX), console encore non localisée sur `v3-a` ; puis, batterie rebranchée et Lunii allumée : ~3,3 V sur 3V3 et, si identifiée, sur UART4_TX au repos |
| Arrêt | **une pastille dépasse 3,6 V** : ne rien y brancher |
| Diagnostics | TX à 0 V au repos : mauvaise pastille ou Lunii en veille |
| À conserver | tableau pastille → signal → tension (statut EXP) dans `docs/hardware/lunii-v3/hardware.md` |

## Étape 3 — Câbler le STLINK-V3MINIE

Après les mesures, éteindre et débrancher l’USB et la batterie avant de
câbler. Rebrancher la batterie après vérification ; ne jamais alimenter
la carte par une sortie de la sonde en même temps que par USB/batterie.

| | |
|---|---|
| Commande | câblage de [first-hardware-steps.md §4.1](first-hardware-steps.md) : en-tête **SWDIO / GND / SWCLK / 3V3 du verso** ; **T_VCC → 3V3, jamais VBAT ni 5 V USB**, SWDIO, SWCLK, GND ; si la console est repérée : T_VCP_RX → PA1, T_VCP_TX → PA0 ; **NRST non câblé** |
| Attendu | sonde reconnue par l'ordinateur ; `ls /dev/tty.usbmodem*` affiche un port |
| Arrêt | échauffement, odeur, LED de la Lunii qui s'éteint au branchement |
| Diagnostics | aucun port série : câble USB de charge seule, ou sonde à mettre à jour |
| À conserver | photo du câblage |

## Étape 4 — Écouter la console du firmware d'origine

| | |
|---|---|
| Commande | `make bench-console NAME=v3-a`, puis allumer la Lunii ; quitter par Ctrl-C |
| Attendu | lignes lisibles à 115200 bauds, dont « [BOOTLOADER]Bootloader v3.0 … Start Lunii firmware… » (DOC, R2 ; [matériel V3](../hardware/lunii-v3/hardware.md)) |
| Arrêt | échauffement ou tension anormale : s’arrêter ; console non localisée : noter puis poursuivre l’identification SWD, sans connexion UART incertaine |
| Diagnostics | rien : inverser T_VCP_RX/T_VCP_TX, vérifier T_VCC et GND ; caractères illisibles : débit faux (rester à 115200 d'abord) |
| À conserver | le journal `…-console.log` (preuve EXP du débit et des messages) |

## Étape 5 — Identifier le MCU par SWD (lecture seule)

| | |
|---|---|
| Commande | Lunii allumée : `make bench-identify NAME=v3-a` |
| Attendu | `DEV_ID 0x452`, FLASH_OPTCR lisible, **RDP niveau 1** (octet différent de 0xaa et 0xcc, par exemple 0xbb), verdict « Lunii V3 probable … RAM seulement » ; taille de flash facultative, 64 Kio si lisible ; QSPI informative uniquement |
| Arrêt | verdict **REFUS** (autre MCU, RDP 0 ou 2, FLASH_OPTCR illisible, taille lisible différente de 64 Kio) : **s'arrêter**, ne rien tenter d'autre |
| Diagnostics | « non connecté » : SWDIO/SWCLK inversés, T_VCC absent, fils trop longs (viser < 15 cm), baisser `adapter speed` à 480 dans `lunii-swd.cfg` |
| À conserver | `…-identity.json` et le journal OpenOCD |

## Étape 6 — Premier firmware OpenLunii en RAM (jalon 1)

| | |
|---|---|
| Commande | `make bench-run NAME=v3-a FW=bringup` (taper **`v3:v3-a`** quand l’outil le demande), puis `make bench-console NAME=v3-a` |
| Attendu | « === OpenLunii bring-up V3 (exécution en RAM) === », ligne `profile:` avec profil choisi, suggestion PD3/PD4, stabilité et détection automatique désactivée ; IDCODE 0x452, état des entrées ; touches `h` (aide), `v` (entrées) répondent |
| Arrêt | l'outil refuse le chargement : lire la raison, ne pas forcer |
| Diagnostics | écran/console inchangés : `reset halt` sous RDP 1 reste HYP (ADR 0013), ne pas contourner les gardes ; arrêt après bannière : accès UID/taille potentiellement bloqué sous RDP 1 (HYP) |
| À conserver | console, `…-identity.json`, rapport `make bench-report NAME=v3-a` |

La preuve minimale exige une bannière et au moins trois ticks successifs.
Sans console identifiée, s’arrêter à l’identification. Le suivi du compteur
en SRAM nécessite une session de débogage distincte, encore à valider.
Éteindre puis rallumer suivant le guide du banc et vérifier le retour du
firmware d’origine.

Avec console, conserver la ligne `profile:`. Les correspondances PD3
(ampli) et PD4 (chargeur) sont **DOC-D**, pas EXP ; voir la
[matrice GPIO](../hardware/gpio-matrix.md). Les straps vérifient le profil
choisi à la compilation, sans sélection automatique. `diag-audio` et
`diag-mp3` refusent de piloter l’ampli en cas de désaccord ou de straps
instables ; les profils MAX9792 n’ont pas de séquence OpenLunii disponible.
S’arrêter sur un refus ; ne pas le contourner. Consigner les observations
dans la [compatibilité V3](../hardware/lunii-v3/compatibility.md).

## Étapes 7 à 11 — Diagnostics indépendants

Chacun se lance avec `make bench-run NAME=v3-a FW=<diag>` puis
`make bench-console NAME=v3-a`. Entre deux diagnostics, éteindre et rallumer
la Lunii. Les messages attendus sont détaillés dans
[drivers.md](../hardware/lunii-v3/drivers.md) §6.

| Étape | FW | Attendu (PASS) | Arrêt / diagnostic | À conserver |
|---|---|---|---|---|
| 7 | `diag-input` | profil/révision affichés ; boutons, molette et USB observés ; jack lu passivement, sans validation de la détection analogique | aucun changement : câblage, lecture ou brochage à vérifier (HYP) ; noter les changements observés (`v`) | console + tableau bouton → broche (EXP) |
| 8 | `diag-lcd` | barres de couleur, damier, texte « OpenLunii » ; débits SPI | écran blanc : vérifier alimentation, SPI et initialisation ; couleurs inversées : vérifier le bit BGR de MADCTL (pistes HYP) | console + **photo de l'écran** |
| 9 | `diag-audio` | après appui OK : 2 s de 440 Hz **faible** sur le haut-parleur (ou casque si branché) | aucun son : noter l'état PC4/PC5/PB0 ; claquement fort : arrêter, couper l'alimentation | console + observation (volume, claquement) |
| 10 | `diag-sd` | type de carte (SDHC), capacité de la carte insérée, liste de la racine (`.content`, `.md`, `.pi`, `version`…), CRC et débit d'un fichier | erreur d'init : noter l'étape (CMD8, ACMD41…) ; la carte n'est **jamais** écrite | console |
| 11 | `diag-mp3` | lecture 10 s d'un MP3 à volume faible ; fréquence d'échantillonnage, temps de décodage, sous-alimentations du tampon | nécessite un MP3 de test sur la SD (copie par USB avec le firmware d'origine, **décision du mainteneur**) | console |

**Jalon 2 atteint** quand `diag-mp3` joue le fichier sans sous-alimentation.

## Fin de séance

| | |
|---|---|
| Commande | `make bench-report NAME=v3-a` ; débrancher la sonde ; éteindre/rallumer la Lunii |
| Attendu | rapport Markdown dans `bench-results/v3-a/<horodatage>/report.md` ; la Lunii fonctionne comme avant (histoires lisibles) |
| Arrêt | — |
| Diagnostics | si la Lunii ne redémarre pas normalement : débrancher la sonde, vérifier alimentation et batterie ; éteindre et débrancher l’USB avant de débrancher/rebrancher la batterie ; s’arrêter si le défaut persiste, aucune restauration par flash |
| À conserver | rapport, journaux, photos ; mettre à jour ROADMAP (validation : date, appareil, journal) et `hardware.md` (faits EXP) |
