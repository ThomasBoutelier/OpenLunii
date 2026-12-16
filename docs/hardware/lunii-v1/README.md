# Lunii V1

Statut global : **INC**. Aucune documentation matérielle dans les dépôts de
référence.

Indices disponibles :

- Lunii.QT (`pkg/api/constants.py`) identifie la V1 par l'USB VID/PID
  `0x0c45:0x6820` (et `0x0c45:0x6840` après mise à jour 2.x). Le VID `0x0c45`
  appartient à Sonix Technology : le MCU de la V1 serait donc un **Sonix**,
  pas un STM32 — **HYP**.
- STUdio (`README.md`) : les appareils au firmware 1.x utilisent un
  « protocole USB bas niveau » (pas de stockage de masse) — DOC.
- Tsukuyomi : analyse du format de la carte SD brute de la V1 (format
  « Raw ») — DOC, sans information matérielle.

Le support de la V1 est en phase 5 et conditionné à une étude préalable
(ouverture, photo de la carte, identification du MCU). Si le MCU est bien un
Sonix, la portabilité de notre code applicatif (C11 sans dépendance
matérielle) resterait possible, mais pas celle des pilotes ni de la
toolchain.

## Observation d'une carte (2026-12-15, EXP)

Carte de pièce détachée du mainteneur, présumée « V1 » (à confirmer par le
VID/PID USB) :

- Sérigraphie « L02-01 V2.7 » (révision du PCB, pas la génération du produit)
  et date « 20180507 ».
- **MCU en puce nue sous résine noire (chip-on-board)** : aucun marquage
  lisible, pas de boîtier LQFP. Compatible avec l'hypothèse Sonix (HYP).
- Prise micro-USB ; connecteur 2×5 « CN3 » peuplé (rôle inconnu : programmation
  ou débogage ? INC) ; flash SPI 8 broches « U3 » au verso (marquage partiel).
- Pastilles d'écran sérigraphiées WR, CS, RD, RS, D8–D15, RST, LEDK, VCC, GND :
  **écran parallèle 8080 sur 8 bits** (différent du SPI de la V2/V3).
- K1 : commutateur rotatif à 10 positions (molette absolue).
- Pastilles AIN / AOUT / GND1 près des boutons SW1, SW4, SW2.

Le code applicatif portable reste utilisable ; pilotes et toolchain : non.
