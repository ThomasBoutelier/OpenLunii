# Références externes

Clonées dans `references/` (exclu de Git) le 2026-12-15, toutes branches
distantes récupérées (`git clone --no-single-branch`).

| Id | Dépôt | Branche / commit étudié | Licence | Réutilisation de code |
|---|---|---|---|---|
| R1 | [o-daneel/Lunii.RE](https://github.com/o-daneel/Lunii.RE) | `main` @ `95ac487` (2023-11-30) | **aucune** (tous droits réservés) | **Interdite.** Utilisé comme documentation uniquement. |
| R2 | [o-daneel/Lunii_v3.RE](https://github.com/o-daneel/Lunii_v3.RE) | `v3_hw` (seule branche) @ `3894015` (2024-02-20) | **aucune** | **Interdite.** Documentation uniquement. Contient des binaires firmware Lunii (dumps) : ne pas les redistribuer. |
| R3 | [o-daneel/Lunii.QT](https://github.com/o-daneel/Lunii.QT) | `main` @ `c8afe43` (2025-12-21) ; autres branches `ffmpeg_download`, `story_lib_mgmt` | GPL-3.0 | Possible seulement sous GPL-3.0 ; non utilisé. Utile : téléchargement des `fa.bin` officiels (`pkg/api/firmware.py`). |
| R4 | [marian-m12l/studio](https://github.com/marian-m12l/studio) | `master` @ `aaf1e81` (2025-10-01) ; branches `feature/*` | MPL-2.0 | Non utilisé (formats d'histoires hors périmètre). |
| R5 | [danksz/tsukuyomi](https://github.com/danksz/tsukuyomi) | `master` @ `d32995f` (2021-02-23) | **aucune** | Interdite. Format SD V1 uniquement. |
| R6 | [advplyr/audiobookshelf](https://github.com/advplyr/audiobookshelf) | `master` @ `71f9e3e` (2026-12-14) | GPL-3.0 | Non utilisé : on s'appuie sur l'API HTTP documentée (https://api.audiobookshelf.org/), pas sur le code serveur. |

Remarque juridique (non-avis) : l'absence de licence sur R1/R2/R5 signifie
que **le code** ne peut pas être copié ; les **faits** techniques (adresses,
brochages, algorithmes) qu'ils documentent peuvent servir de documentation.
Chaque fait repris ici cite sa source.

## Dépendances tierces vendorisées

Voir [firmware/third_party/VERSIONS.md](../../firmware/third_party/VERSIONS.md) :
CMSIS (Apache-2.0), jsmn (MIT), minimp3 (CC0). Toutes compatibles avec une
licence libre au choix du projet.

## Firmwares alternatifs existants

Recherche effectuée le 2026-12-15 (dépôts ci-dessus + recherche web) :

- **Aucun firmware alternatif complet publié** pour les Lunii V1/V2/V3.
- R1 (V2) décrit la faisabilité d'un firmware modifié (patch du firmware
  d'origine + CRC recalculé) : pas de code publié.
- R2 (V3) mentionne un « nouveau bootloader sans signature » réalisé (TODO
  ✅), **non publié**, et un firmware principal modifié en cours.
- STUdio, Lunii.QT, Tsukuyomi : gestion des histoires sur la SD, pas de
  firmware.
- « LuniiOs » (cité par R2, bastien8060/Lumiios) : lecteur d'histoires en
  Python côté PC, pas un firmware.

Conclusion : rien à réutiliser directement ; OpenLunii part d'une base
propre en s'appuyant sur la documentation de R1/R2.

## Sources ST / composants

- STM32F730x8 datasheet (DS12535), présente dans R1/R2 `docs/` ; table 12
  (fonctions alternatives) utilisée pour UART4 = AF8 sur PA0/PA1, DAC_OUT1/2
  = PA4/PA5.
- RM0431 (manuel de référence STM32F72x/73x), PM0253 (Cortex-M7).
- Datasheets AT25SF041, AT25SF161, ST25DV04K, ESP32-MINI-1 dans R2 `docs/`.
