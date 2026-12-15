# 0004 — Décodeur MP3 : minimp3 ; format MP3 mono CBR

Statut : accepté (2026-12-15)

## Contexte
Candidats : Helix MP3 (virgule fixe, optimisé ARM, licence RPSL/RCSL de
RealNetworks — compatibilité avec une licence libre délicate) et minimp3
(CC0, mono-fichier, virgule flottante simple précision).
Le STM32F730 a une FPU simple précision (Cortex-M7, jusqu'à 216 MHz).

## Mesures (hôte et cible, 2026-12-15)
| | minimp3 |
|---|---|
| Code ARM -Os (avec notre enveloppe) | ~16 Ko |
| État décodeur | 6,7 Ko (+ 4 Ko de tampon d'entrée) |
| Pile pendant un décodage | à mesurer sur cible |
| Exactitude | identique à FFmpeg sur nos fixtures (nombre d'échantillons, fréquence ±2 Hz) |
| CPU sur cible | **non mesuré** (aucun essai matériel) |

Helix n'a pas été intégré : son avantage (virgule fixe, quelques Mo/s de
moins) est surtout utile sans FPU ; sa licence est un risque.

## Décision
minimp3 (CC0), compilé avec `MINIMP3_ONLY_MP3` et `MINIMP3_NO_SIMD`.
Format imposé par l'outil d'import : MP3 mono, CBR 64 kbit/s, 44,1 kHz, sans
ID3 ni trame Xing. Le CBR rend le saut temporel exact par calcul d'offset.

## À vérifier sur cible
Charge CPU à 16 MHz (HSI) puis à 216 MHz : si minimp3 ne tient pas le temps
réel à la fréquence retenue pour l'autonomie, réévaluer Helix ou baisser la
fréquence d'échantillonnage (22,05 kHz suffit pour la voix).
