# 0002 — V2 d'abord, premier code exécuté en RAM

> **Remplacé par [ADR 0014](0014-v3-only-active-target.md)** (2026-12-16) : la V2 est une cible historique.

Statut : accepté (2026-12-15)

## Contexte
V2 : SWD actif, RDP 0, firmware vérifié par CRC (R1). V3 : RDP 1, signature
ECDSA, effacement de la flash interne pour revenir en RDP 0 (R2). Exigence :
préserver le matériel, ne pas effacer le firmware existant au premier jalon.

## Décision
1. Cible initiale : V2.
2. Premier jalon : chargement **en RAM** par SWD (`make run-ram`), aucune
   écriture flash. Garde-fou automatique sur les adresses de l'ELF.
3. L'installation par `fa.bin` (persistante) n'est envisagée qu'après :
   sauvegarde complète vérifiée, confirmation de l'algorithme CRC sur une
   image officielle, test de la restauration par `fa.bin` officiel, et
   validation humaine explicite.

## Conséquences
- Développement en RAM limité à 256 Ko code+données : suffisant jusqu'au
  premier MP3.
- Nécessite une sonde SWD et un accès physique aux points de test.
