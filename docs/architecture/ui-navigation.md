# Navigation et ergonomie

Implémentée dans `firmware/app/ui/ol_ui.c`, testée dans `tests/unit/test_ui.c`.

## Écrans

| Écran | Contenu (320×240) |
|---|---|
| **Bibliothèque** | carrousel : **une couverture plein écran** par livre, titre en surimpression, indicateur « en cours ». La fiche du livre *est* l'écran de bibliothèque : pas de liste de texte. |
| **Lecteur** | couverture réduite, chapitre en cours, barre de progression, état, minuterie |
| **Chapitres** | 3 lignes visibles (précédent / sélectionné / suivant), gros caractères |
| **Réglages** | minuterie, pas de la molette |

## Commandes

| Entrée | Bibliothèque | Lecteur | Chapitres | Réglages |
|---|---|---|---|---|
| Molette | livre suivant/précédent (boucle) | ±30 s (réglable 10/30/60 s) | chapitre suivant/précédent | réglage suivant |
| OK | ouvrir et **lancer la lecture** (reprise) | ouvrir les chapitres | aller au chapitre | changer la valeur |
| OK long | – | – | retour au lecteur | – |
| Pause | lecture/pause du livre en cours | lecture/pause | lecture/pause | retour |
| Pause long | minuterie : 15 → 30 → 45 → 60 → arrêt | idem | idem | idem |
| Maison | retour au lecteur si un livre est chargé | bibliothèque (positionnée sur le livre en cours ; la lecture continue) | retour au lecteur | retour |
| Maison long | réglages | réglages | réglages | – |
| Molette latérale | volume (analogique) ; marche/arrêt si le potentiomètre a un interrupteur (HYP) | | | |

Justifications :
- un enfant doit pouvoir **écouter en deux gestes** : tourner, OK ;
- la molette boucle plutôt que de buter silencieusement ;
- « Maison » ne coupe jamais le son ; seul « Pause » le fait ;
- les fonctions avancées sont sur appui long, hors du chemin principal.

Ces choix sont à valider avec des utilisateurs réels une fois l'écran
fonctionnel.
