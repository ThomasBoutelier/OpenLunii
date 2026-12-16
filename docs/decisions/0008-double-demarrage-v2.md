# 0008 — Cohabitation du firmware officiel et d'OpenLunii (V2)

> **Remplacé par [ADR 0014](0014-v3-only-active-target.md)** (2026-12-16) : la V2 est une cible historique ; travaux conservés sous le tag `v2-final`.

Statut : accepté pour étude (2026-12-15). Aucune implémentation et aucune
écriture sur un appareil tant que les prérequis expérimentaux ne sont pas
levés.

## Contexte (faits établis, voir docs/reverse-engineering/v2-bootloader.md)

- Le bootloader (flash interne, intouchable) s'exécute à **chaque**
  démarrage ; hors réveil de veille, il installe `/fa.bin` dans la moitié
  principale de la QSPI après vérification d'un CRC-32 que nous savons
  calculer.
- Il exécute toujours le firmware situé à **0x90000000** (XIP). Le firmware
  officiel v2.22 (221 Ko) est lié à cette adresse absolue : il n'est pas
  relogeable sans patch binaire.
- QSPI 512 Ko : principal [0, 256 Ko) mis à jour ; secours [256 Ko, 512 Ko)
  jamais réécrit, recopié sans vérification de CRC si le principal est
  invalide. Il occupe 118 Ko ; ~136 Ko libres derrière lui.
- RAM 256 Ko ; le firmware officiel n'est pas exécutable depuis la RAM (lié en QSPI).
- La conservation du firmware de secours est une exigence forte.

## Options

| | A. Bascule par `fa.bin` (chemin officiel) | B. Boot manager OpenLunii en 0x90000000 + OpenLunii en QSPI, firmware officiel conservé comme fichier | C. OpenLunii dans l'espace libre derrière le secours + firmware officiel patché (crochet au démarrage) | D. OpenLunii chargé depuis la SD en RAM par un boot manager | E. Bootloader remplacé |
|---|---|---|---|---|---|
| Principe | Deux fichiers sur la SD : `openlunii.fa.bin` et `lunii-officiel.fa.bin`. Basculer = copier l'un en `/fa.bin` et redémarrer ; c'est le bootloader Lunii qui réécrit le principal | Un petit gestionnaire choisit au démarrage ; pour revenir à l'officiel, il réécrit lui-même le principal | Patch du Reset_Handler officiel : bouton tenu → saut vers OpenLunii lié à 0x9005E000 | Le gestionnaire charge `openlunii.bin` en RAM et l'exécute | Notre propre bootloader en flash interne |
| Écritures QSPI | Moitié principale, par le bootloader officiel | Moitié principale, par notre code | Zone libre de la moitié haute (même secteurs que le secours : risque) | Aucune après installation du gestionnaire | Flash interne |
| Firmware de secours | Intact | Intact | **Menacé** (effacement par secteurs de 4 Ko adjacents) | Intact | Intact mais bootloader perdu |
| Firmware officiel | Restaurable à l'identique (fichier officiel non modifié) | Restaurable | **Modifié** (binaire propriétaire patché : licence, fragile aux mises à jour) | **Impossible à exécuter** (0x90000000 occupé) sans réécriture | Dépend de notre bootloader |
| Taille max OpenLunii | 256 Ko - 4 (XIP) | 256 Ko moins le gestionnaire | ~136 Ko | ~150 Ko code + données dans 256 Ko de RAM : **insuffisant** | 256 Ko |
| Récupération d'un OpenLunii planté | `fa.bin` officiel copié sur la SD avec un ordinateur + redémarrage à froid ; SWD toujours possible | Idem si le gestionnaire est sain ; sinon secours/SWD | Mise à jour officielle écrase le patch | Idem B | SWD seulement |
| Mises à jour officielles (app Lunii) | Remplacent OpenLunii (comportement attendu, réversible) | Remplacent tout | Cassent le crochet | Remplacent tout | Bloquées ou à gérer |
| Durée d'une bascule | ~10-20 s (effacement 4 × 64 Ko + écriture), HYP | idem | instantanée | ~2 s | – |
| Risque matériel | Le plus faible : chemin utilisé par Lunii à chaque mise à jour | Coupure pendant notre réécriture → CRC invalide → le bootloader restaure le **secours v2.16** (récupérable) | Élevé | Faible | **Inacceptable** (données d'appareil, SNU) |
| Complexité | Faible (menu « Revenir au firmware Lunii » + copie de fichier + reset) | Moyenne | Élevée | Moyenne | Élevée |

Autres pistes écartées : exécuter l'officiel depuis la RAM (lié en QSPI) ;
remapper la QSPI (le contrôleur ne propose pas de décalage en mode mémoire) ;
JTAG/SWD comme mode de démarrage normal (réservé au développement).

## Décision

**Option A** pour la V2 :

1. OpenLunii est distribué comme un `fa.bin` lié à 0x90000000, ≤ 0x3FFFC
   octets ; la moitié de secours n'est jamais écrite.
2. OpenLunii propose dans ses réglages « Revenir au firmware Lunii » :
   copie de `/openlunii/lunii-officiel.fa.bin` (fourni par l'utilisateur,
   vérifié par `lunii_fw_v2.py verify`, jamais redistribué par le projet)
   en `/fa.bin`, synchronisation FatFs, puis reset système (pas de mise en veille).
3. Retour vers OpenLunii depuis l'officiel : l'utilisateur copie
   `openlunii.fa.bin` en `fa.bin` sur la SD (USB ou lecteur de carte), puis
   redémarre l'appareil à froid.
4. Chien de garde actif dans OpenLunii pour garantir qu'un blocage redonne
   la main au bootloader.

L'option B reste une évolution possible si la bascule A s'avère trop lente
ou peu pratique ; elle ne serait étudiée qu'après des essais réussis de A.

## Prérequis expérimentaux (bloquants, ordre imposé)

1. Sauvegarde complète vérifiée (`make backup`), copiée hors machine.
2. Observer sur la console UART4 qu'un `fa.bin` **officiel** est installé
   au démarrage (messages « check for firmware update », « found fa.bin »,
   « bytes written ») et noter les conditions réelles (USB branché ou non,
   reset, sortie de veille).
3. Vérifier qu'un `fa.bin` **invalide** (1 octet modifié) est refusé et
   supprimé sans rien effacer.
4. Seulement ensuite, avec validation écrite du mainteneur : premier
   `fa.bin` OpenLunii minimal (bring-up), puis retour à l'officiel.

## V3

Le firmware V3 est signé (ECDSA) et chiffré ; seul un bootloader modifié
permettrait la cohabitation, ce qui impose de passer RDP 1 → 0 et donc
d'effacer la flash interne et les données d'appareil. Hors périmètre tant
qu'aucune sauvegarde de ces données n'est possible.
