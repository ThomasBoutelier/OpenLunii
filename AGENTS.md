# AGENTS.md — mémoire du projet OpenLunii

Lire ce fichier en entier avant toute intervention (humaine ou IA).

## Contexte

Firmware alternatif libre pour les Lunii « Ma Fabrique à Histoires » :
lecteur de livres audio autonome pour enfants. Cible initiale **V2**
(STM32F730, SWD ouvert, firmware vérifié par CRC), cible principale à terme
**V3** (même MCU + ESP32-MINI-1, mais RDP 1 et signature ECDSA). V1 :
matériel différent (MCU Sonix probable), phase 5.

Le mainteneur est ingénieur systèmes/DevOps, novice en embarqué : toute
manipulation matérielle doit être décrite pas à pas
(docs/development/first-hardware-steps.md).

## Objectifs

MVP : lecture MP3 depuis la SD, bibliothèque, chapitres, pause, ±30 s,
reprise exacte après coupure, minuterie, volume, batterie, hors ligne.
Ensuite (V3) : Wi-Fi, Audiobookshelf (catalogue, téléchargement, progression
bidirectionnelle, profils), offline-first, OTA avec récupération.
Hors périmètre : histoires interactives Lunii, leur chiffrement, le cloud
Lunii, le streaming.

## Règles de sécurité (impératives)

1. **Ne jamais déclencher automatiquement** une opération de flash,
   d'effacement, de modification des option bytes, de changement de niveau
   RDP ou de « mass erase ». Pas de `st-flash write`, pas de `flash write_image`,
   pas de `stm32f2x unlock`, pas de « connect under reset + erase ».
2. Passer de RDP 1 à 0 **efface la flash interne** (bootloader + données
   uniques de l'appareil). Interdit sans sauvegarde vérifiée et accord écrit.
3. Toute opération potentiellement irréversible exige une **validation
   humaine explicite**, au cas par cas.
4. Privilégier les opérations non destructives : lecture, exécution en RAM.
5. Un `fa.bin` officiel **n'est pas** une sauvegarde intégrale.
6. Ne jamais présenter une hypothèse comme un fait. Statuts : DOC / EXP /
   HYP / INC (docs/hardware/README.md).
7. Ne jamais annoncer qu'un pilote « fonctionne » s'il n'a été que compilé
   ou testé en simulation.
8. Ne pas publier le dépôt ni envoyer de données d'appareil à un service
   externe sans autorisation.
9. Dumps, sauvegardes, numéros de série, clés et secrets : jamais dans Git
   (`backups/`, `references/` ignorés).

## Architecture (résumé ; détails : docs/architecture/overview.md)

- `firmware/app/` : C11 portable, aucune dépendance matérielle, aucune
  allocation dynamique. Compile pour l'hôte et pour Cortex-M7.
- Ports (interfaces) : `ol_fs_port_t`, `ol_audio_port_t`, `ol_slot_store_t` ;
  implémentations desktop dans `simulator/ports/`.
- `firmware/bsp/stm32f7/` : registres CMSIS, pas de HAL pour l'instant.
- `firmware/boards/<carte>/` : tout ce qui diffère entre générations.
- Super-loop + IRQ/DMA, pas de RTOS (ADR 0003).
- Progression : A/B + séquence + CRC, écriture sur événement ou ≤ 1/30 s
  (ADR 0005).
- Audio : minimp3, MP3 mono CBR, DAC 12 bits + TIM6 (ADR 0004).

## Conventions

- Langue : documentation et commentaires en **français** ; identifiants en
  anglais, préfixe `ol_` (C), `OL_` (macros).
- Codes de retour `ol_status_t` (0 = OK, négatif = erreur).
- Warnings stricts + `-Werror` (hôte et cible) ; tests hôte sous ASan/UBSan.
- Tout nouveau module de `firmware/app/` vient avec ses tests
  (`tests/unit/test_<module>.c`, mini-framework `ol_test.h`).
- Commits atomiques, messages en français à l'impératif, préfixés par la
  zone (`app:`, `firmware:`, `docs:`, `tools:`, `build:`).
- Chaque fait matériel cite sa source (dépôt, commit, fichier) et son statut.
- Décisions structurantes : un ADR dans `docs/decisions/`.
- Mettre à jour ROADMAP.md (avancement réel) et CHANGELOG.md.

## Commandes utiles

```sh
make toolchain                 # ARM GNU 14.3.rel1 dans .toolchain/
make test                      # ctest : 7 suites unitaires + intégration + outils Python
make firmware                  # build/firmware/lunii-v2-bringup-{ram,qspi}.elf
make sim [SD=chemin]           # simulateur terminal
make run-ram                   # SWD : charge le bring-up V2 EN RAM (aucune écriture flash)
make backup NAME=v2-a          # SWD : sauvegarde en lecture seule
tools/audiobook-converter/ol_convert.py livre.m4b --sd <racine>
tools/firmware-flash/lunii_fw_v2.py analyze <fa.bin officiel>   # teste les hypothèses CRC
scripts/fetch-third-party.sh   # met à jour les dépendances épinglées
```

## Contraintes matérielles clés (V2)

- STM32F730Z8T6 : 64 Ko flash interne (occupée par le bootloader Lunii — ne
  pas toucher), 256 Ko RAM, QSPI 512 Ko à 0x90000000 (firmware principal
  256 Ko + secours 256 Ko).
- Écran 320×240 (bus SPI4 probable, contrôleur inconnu), audio par DAC
  interne → PAM8019, SD en SDMMC2, NFC ST25DV en I2C.
- Horloge : rester sur HSI 16 MHz tant que la fréquence du quartz HSE est
  inconnue.
- Console : UART4 PA0/PA1 (DOC en V3, HYP en V2).

## Décisions importantes

Voir docs/decisions/README.md. Ouverte : licence du projet (ADR 0006).

## Documentation détaillée

- docs/hardware/ : composants, GPIO, mémoire, par génération
- docs/development/ : toolchain, méthodes de démarrage, sauvegarde,
  premières manipulations
- docs/reverse-engineering/references.md : sources, commits, licences
- docs/protocols/ : STM32 ↔ ESP32
- docs/troubleshooting/ : problèmes rencontrés
