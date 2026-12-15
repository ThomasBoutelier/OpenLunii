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
