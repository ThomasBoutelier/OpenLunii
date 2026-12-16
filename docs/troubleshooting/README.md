# Dépannage

Format : symptôme → cause → solution, avec date.

## Développement hôte

- **`make test` échoue sur `strtok_r`/`strnlen` non déclarés (Linux)** →
  C11 strict sous glibc → `_POSIX_C_SOURCE=200809L` est défini par
  `CMakeLists.txt` (2026-12-15).
- **Test MP3 : fréquence mesurée fausse** → le comptage naïf des passages
  par zéro est perturbé par le bruit de quantification et par le silence de
  délai de l'encodeur → hystérésis et mesure entre premier et dernier
  passage (2026-12-15).

## Firmware

- **`logf` en conflit avec la fonction mathématique** : ne pas nommer une
  fonction comme une fonction de la libc (2026-12-15).
- **`undefined reference to _sbrk` à l'édition de liens** : les stubs
  système d'une bibliothèque statique ne sont pas retenus ; le BSP est une
  bibliothèque `OBJECT` (2026-12-15).

## Diagnostics de banc V3

Lancer `make bench-report NAME=v3-a` pour la dernière séance. Pour
inspecter des fichiers hors ligne :

```sh
python3 tools/bench/diagnose.py --log identify.log --probe identity.json --console console.log --after-run --csv gpio.csv
```

Utiliser `--after-run` uniquement pour une capture couvrant un lancement
RAM. Répéter `--log` pour plusieurs journaux OpenOCD. Les outils appliquent
exclusivement la politique V3 : RDP 1 requis, RAM uniquement, confirmation
`v3:<nom>`. Aucun outil de sauvegarde V3 n’est disponible. Aucun firmware
OpenLunii n’a encore tourné sur appareil ; les diagnostics matériels
ci-dessous sont des vérifications à effectuer, pas des pannes déjà observées.

| Indice | Première vérification |
|---|---|
| `open failed` ou `no device found` | Connexion USB de la sonde, pilote et permissions. |
| `init mode failed` ou `DAP transaction stalled` | Alimentation, masse commune et contacts SWD ; réduire la vitesse de la sonde. |
| Avertissement de tension ou mesure sous 2,7 V | Vérifier la batterie et mesurer 3V3 par rapport à GND. Sur STLINK-V3MINIE, T_VCC va sur **3V3, jamais VBAT ni 5 V USB**. |
| DEV_ID inattendu, FLASH_OPTCR illisible, RDP 0 ou 2 | **S’arrêter**. Vérifier modèle et journal d’identification. Ne modifier ni RDP ni les option bytes ; aucune écriture/aucun effacement flash. |
| Taille de flash illisible | Tolérée sous RDP 1 ; si lisible, elle doit être 64 Kio. Un autre refus ne doit pas être ignoré. |
| Délai d’arrêt du cœur dépassé | Vérifier alimentation et stabilité SWD. `reset halt` sous RDP 1 reste HYP (ADR 0013) ; ne pas essayer de déprotéger l’appareil. |
| UART vide ou illisible | Vérifier PA0/PA1, masse et 115200 bauds ; fournir du trafic répété pour l’autobaud. UART4 reste non localisée sur `v3-a` ; ne pas connecter de points incertains. |
| Bannière absente après lancement RAM | Examiner ELF et journaux du chargeur, IWDG et câblage UART. Comparer les messages d’origine à l’heure du lancement. Un arrêt après bannière peut venir des lectures UID/taille sous RDP 1 (HYP, ADR 0013). Sans UART, suivre l’essai `diag-lcd` de la première séance. |
| Profil refusé par `diag-audio` ou `diag-mp3` | Conserver la ligne `profile:` du bring-up : profil choisi, PD3/PD4 et stabilité. Vérifier le choix explicite CMake `-DOL_V3_PROFILE=<nom>` ([configuration](../development/toolchain.md)) ; défaut `none` (refus systématique tant qu’aucun profil n’est choisi). Les straps vérifient ce choix, sans détection automatique. Ne pas contourner le refus sur désaccord, straps instables ou profil MAX9792 sans séquence disponible. |
| QSPI non mappée | Information uniquement : la lecture QSPI sous RDP 1 reste une question ouverte (ADR 0013), sans effet sur l’autorisation RAM. Ne pas écrire ni effacer. |

Voir la [liste de contrôle](../development/bench-checklist.md), la
[première séance](../development/first-session.md), les
[limites de sauvegarde](../development/backup-restore.md) et la
[compatibilité V3](../hardware/lunii-v3/compatibility.md).
