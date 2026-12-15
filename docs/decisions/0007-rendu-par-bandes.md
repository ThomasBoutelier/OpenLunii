# 0007 — Rendre l’interface par bandes horizontales

**Statut** Accepté.

Un écran de 320 × 240 pixels RGB565 occuperait 153 600 octets, en plus de
la bibliothèque, du décodeur et des tampons audio. Le module graphique
compose une bande à la fois dans un tampon fourni par l’appelant. La
hauteur est configurable pour adapter la mémoire et la fréquence des
transferts. Le simulateur SDL utilise le même rappel de transfert que le
futur pilote d’écran. Les tests comparent les pixels produits pour
plusieurs hauteurs, y compris une dernière bande incomplète.
