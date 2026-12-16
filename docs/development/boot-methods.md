# Méthodes pour exécuter notre propre firmware

Objectif du premier jalon : exécuter notre code **en RAM sur une V3**,
sans écriture flash. La V3 est la seule cible active
([ADR 0014](../decisions/0014-v3-only-active-target.md)). Aucun firmware
OpenLunii n’a encore tourné sur appareil : les outils sont implémentés,
leur fonctionnement matériel reste à valider.

## Synthèse V3

| Méthode | Écrit en flash ? | Prérequis / limites | Statut |
|---|---|---|---|
| Chargement en RAM par SWD (GDB/OpenOCD) | Non | Sonde, accès SWD, DEV_ID 0x452, FLASH_OPTCR lisible, RDP 1 requis | Outils implémentés ; exécution sur appareil non validée (HYP, ADR 0013) |
| Installation non invasive, entièrement logicielle (USB, SD, Wi-Fi/OTA, récupération officielle) | Selon la méthode éventuelle | Firmware principal signé ECDSA, mises à jour chiffrées AES (DOC, R2) ; aucune méthode connue pour notre code | Recherche, aucune méthode validée |
| Bootloader système ST (BOOT0 → DFU/UART) | Aucune écriture autorisée dans ce parcours | Accès BOOT0 et faisabilité sous RDP 1 à étudier | INC sur ces cartes |
| Remplacement du bootloader interne | Oui, destructif | Hors procédure de banc ; données uniques perdues lors de RDP 1 → 0 | Recherche strictement encadrée sur `v3-a` seulement (ADR 0014), pas une installation grand public |

Sources documentaires : [matériel V3](../hardware/lunii-v3/hardware.md),
[références R2 et ST](../reverse-engineering/references.md),
[ADR 0013](../decisions/0013-v3-development-target-ram-only.md), amendé par
[ADR 0014](../decisions/0014-v3-only-active-target.md).
L’installation entièrement logicielle reste un objectif majeur, sans
promesse de résultat : voir [recherche sur l’installation](../installation/README.md).

## A — Chargement en RAM par SWD (parcours actif)

Le chargeur identifie le MCU, exige RDP 1, vérifie l’ELF, demande la
confirmation **`v3:<nom>`**, puis utilise `reset halt`, `load` dans la RAM,
positionne SP/PC et détache le débogueur. Le comportement de `reset halt`
sous RDP 1 est encore **HYP**, pas une preuve d’exécution.

```sh
make firmware
make bench-identify NAME=v3-a
make bench-run NAME=v3-a FW=bringup
make bench-console NAME=v3-a
```

Sans console localisée, `FW=diag-lcd` permet de rechercher une preuve
visible. Voir la [première séance](first-session.md) et les
[premières manipulations](first-hardware-steps.md).

Garde-fous implémentés :

- Images `lunii-v3-bringup-ram.elf` et `lunii-v3-diag-{input,lcd,audio,sd,mp3}-ram.elf`
  dans `build/firmware/`, liées avec
  [stm32f730_ram.ld](../../firmware/linker/stm32f730_ram.ld).
- `scripts/check_elf_regions.py` refuse les segments chargeables hors RAM,
  à la compilation et avant chargement ; l’image de mesure
  `lunii-v3-app-sizecheck.elf` ne doit jamais être chargée.
- `tools/firmware-flash/run-in-ram.sh` conserve la liste de commandes
  interdites et `gdb_flash_program disable` dans la configuration OpenOCD.
- RDP 0 et RDP 2 sont refusés ; la taille flash peut être illisible sous
  RDP 1, mais doit être 64 Kio si lisible. QSPI informative uniquement.
- Le profil est choisi explicitement avec `cmake -DOL_V3_PROFILE=<nom>`
  ([commande complète](toolchain.md)), défaut `none` (rien de dépendant de la révision n'est piloté).
  La ligne `profile:` du bring-up décrit PD3/PD4 ; les straps vérifient
  le choix et la détection automatique reste désactivée. Les diagnostics
  audio/MP3 refusent de piloter l’ampli sur désaccord ou straps instables ;
  les profils MAX9792 n’ont pas de séquence OpenLunii disponible.

Limites : code, données et tampons partagent les 256 Kio de RAM ; voir le
[budget](../architecture/memory-budget.md). Le programme disparaît à la
coupure. Vérifier ensuite le retour du firmware d’origine ; cela n’a pas
encore été validé par une séance RAM. La lecture QSPI sous RDP 1 reste une
question ouverte (ADR 0013) ; aucune sauvegarde complète n’est disponible.

## B/C — SD `fa.bin` personnel et QSPI directe : V2 historique

Ces méthodes V2 ne sont plus un parcours actif. Leur code et leurs
procédures sont conservés au tag `v2-final` ; voir le
[guide des cibles héritées](../hardware/legacy/README.md) et
[l’analyse du bootloader V2](../reverse-engineering/v2-bootloader.md).
Aucune n’a été validée sur appareil et aucune ne s’applique à la V3 par
simple transposition du contrôle CRC.

## D — Bootloader : rappel des risques V3

Sous RDP 1, la flash interne est illisible par le débogueur (DOC, RM0431).
RDP 1 → 0 efface le bootloader et les données uniques (clé AES, IV, numéro
de série, identifiants Wi-Fi). **Ne jamais changer RDP, les option bytes,
écrire ou effacer une flash pendant les séances décrites ici.** RDP 2
reste interdit sur tout appareil ; aucune eFuse ESP32 ne doit être écrite.

L’ADR 0014 admet une recherche destructive sur **`v3-a` uniquement** :
procédure écrite et relue décrivant les pertes, accord explicite du
mainteneur au moment de l’opération et exécution humaine. Aucun outil ne
la déclenche automatiquement et aucun garde-fou ne doit être contourné.
Cette voie exige le démontage et ne satisfait pas l’objectif d’installation
entièrement logicielle. La protection de la flash V2 relève uniquement de
la [documentation historique](../hardware/legacy/README.md), tag `v2-final`.
