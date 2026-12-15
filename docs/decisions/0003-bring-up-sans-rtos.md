# 0003 — Bring-up sans RTOS ni HAL

Statut : accepté (2026-12-15)

## Contexte
Le firmware d'origine utilise FreeRTOS et la HAL ST (R2). Pour le bring-up,
on veut le moins de code possible entre nous et les registres, pour savoir
exactement ce qui est touché sur un matériel mal documenté.

## Décision
- Bring-up : registres via CMSIS uniquement (pas de HAL, pas de CubeMX).
- Application : boucle principale coopérative + interruptions/DMA (audio).
- Introduire STM32 LL/HAL **par pilote** quand cela apporte un gain net
  (SDMMC + FatFs, USB), et FreeRTOS seulement si un besoin concret apparaît
  (V3 : pile réseau côté STM32 ? probablement non, l'ESP32 la porte).
- La logique applicative (`firmware/app`) reste non bloquante et
  indépendante de tout ordonnanceur.

## Conséquences
- Code de bring-up court et auditable (~6 Ko).
- Plus de travail pour SDMMC/USB : on vendorisera alors les pilotes LL/HAL
  nécessaires (BSD-3-Clause) au lieu de tout CubeF7.
