# 0005 — Persistance de la progression

Statut : accepté (2026-12-15)

## Contexte
La progression doit survivre à une coupure brutale (batterie retirée,
enfant qui coupe l'alimentation) sans dépendre d'un arrêt propre. Sur
FAT/SD, une écriture interrompue peut laisser un fichier partiellement
écrit ; les opérations de métadonnées FAT (création, renommage,
redimensionnement) sont les plus risquées.

## Décision
- Deux fichiers de **taille fixe** `system/progress.a` et `.b`, créés une
  fois puis **réécrits sur place** (aucune allocation de clusters ni
  renommage ensuite) ; `f_sync` avant de déclarer l'écriture réussie.
- Chaque image : en-tête + toutes les entrées + **CRC-32** final, et un
  **numéro de séquence** 32 bits (comparaison tolérante au débordement).
- Écriture alternée dans l'emplacement le plus ancien ; au démarrage,
  l'emplacement valide de plus grand numéro gagne.
- Fréquence : immédiate sur événement (pause, chapitre, saut, fin, batterie
  faible, minuterie), sinon au plus une fois toutes les 30 s en lecture.
  Perte maximale en coupure : 30 s d'écoute. Usure : ~120 écritures/heure
  de lecture, 2,8 Ko chacune — négligeable pour une SD.
- Écriture échouée : l'état reste « à écrire » et est retenté au tick suivant.

## Conséquences
- Testé par injection de coupure à chaque position d'octet de l'écriture
  (`tests/unit/test_progress.c`) et par simulation d'arrêt brutal de toute
  l'application (`tests/integration/test_app.c`).
- Limite : 64 livres suivis (éviction LRU au-delà).
- Hypothèse résiduelle : la SD ne corrompt pas un secteur **voisin** lors
  d'une coupure (vrai pour la plupart des cartes, pas garanti). Les deux
  emplacements sont dans des fichiers distincts, donc probablement des
  clusters distincts.
