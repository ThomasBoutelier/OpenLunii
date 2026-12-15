# 0001 — Écrire notre propre firmware

Statut : accepté (2026-12-15)

## Contexte
Deux voies : modifier le firmware officiel (binaire, ~600 Ko, protégé par
le droit d'auteur, dépendant du format chiffré des histoires) ou écrire un
firmware neuf en traitant la Lunii comme une carte de développement.

## Décision
Firmware neuf. Les travaux de rétro-ingénierie (R1, R2) servent uniquement
de documentation matérielle. Aucun code ni binaire Lunii n'est copié dans
ce dépôt.

## Conséquences
- Pilotes à réécrire (écran, audio, SD, entrées), en s'appuyant sur les
  datasheets et sur l'observation du matériel (analyseur logique).
- Pas de compatibilité avec les histoires interactives officielles (hors
  périmètre de toute façon).
- Code redistribuable sous une licence libre de notre choix (ADR 0006).
