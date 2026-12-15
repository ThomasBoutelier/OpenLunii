# 0006 — Références sans licence ; licence du projet

Statut : **accepté** (2026-12-15) — licence GPL-3.0-only retenue par le mainteneur ; publication décidée, après audit d'historique (scripts/audit_history.sh) et accord explicite pour l'envoi.

## Contexte
Lunii.RE, Lunii_v3.RE et Tsukuyomi n'ont pas de licence : leur code n'est
pas réutilisable. Lunii.QT et Audiobookshelf sont GPL-3.0, STUdio MPL-2.0.
Nos dépendances sont Apache-2.0 (CMSIS), MIT (jsmn) et CC0 (minimp3).

## Décision (partie acceptée)
- On ne copie aucun code des dépôts sans licence ; on cite les faits avec
  leur source (dépôt, branche, commit, fichier).
- On ne redistribue aucun binaire Lunii (dumps, `fa.bin`) : `references/`
  et `backups/` sont exclus de Git.
- L'intégration Audiobookshelf passera par son API HTTP documentée, pas par
  son code.

## Question ouverte
Licence d'OpenLunii. Options compatibles avec nos dépendances :
- **GPL-3.0-or-later** : garantit que les dérivés restent libres ;
- **Apache-2.0 / MIT** : réutilisation maximale.
Aucun fichier LICENSE n'est ajouté tant que ce choix n'est pas fait.
