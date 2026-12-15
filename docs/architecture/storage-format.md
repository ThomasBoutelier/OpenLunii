# Format de la carte SD (version 1)

```
/audiobooks/
  <book-id>/
    metadata.json
    cover.bmp          (optionnel)
    001.mp3 002.mp3 …  (un fichier par chapitre)
/system/
  progress.a           (emplacement A, taille fixe)
  progress.b           (emplacement B)
```

Les fichiers d'origine Lunii (`.content/`, `.md`, `.pi`…) peuvent coexister :
OpenLunii les ignore et ne les modifie pas.

## Identifiant de livre

`[a-z0-9_-]{1,32}`, égal au nom du répertoire (vérifié au chargement).
L'outil d'import le calcule ainsi : `slug(titre)` tronqué + `-` + 8
caractères hexadécimaux de SHA-1(titre, auteur, durées des chapitres).
Réimporter le même livre redonne le même identifiant : la progression est
conservée.

## metadata.json

```json
{
  "format": "openlunii-book",
  "version": 1,
  "id": "le-petit-prince-1a2b3c4d",
  "title": "Le Petit Prince",
  "author": "Antoine de Saint-Exupéry",
  "narrator": null,
  "duration_ms": 5520000,
  "cover": "cover.bmp",
  "audiobookshelf_id": null,
  "chapters": [
    {"title": "Chapitre 1", "file": "001.mp3", "duration_ms": 312000}
  ]
}
```

| Champ | Obligatoire | Règles côté firmware |
|---|---|---|
| `format`, `version` | oui | exactement `"openlunii-book"` et `1` |
| `id` | oui | identifiant valide, égal au répertoire |
| `title` | oui | non vide ; tronqué à 63 octets UTF-8 |
| `author`, `narrator` | non | chaîne ou `null` ; 47 octets |
| `cover` | non | nom de fichier dans le répertoire du livre |
| `audiobookshelf_id` | non | identifiant d'élément ABS (39 car.) |
| `duration_ms` | non | **ignoré** : recalculé comme somme des chapitres |
| `chapters[]` | oui, 1 à 128 | `file` (sans `/`) et `duration_ms` (entier ≥ 0) obligatoires ; `title` optionnel (47 octets) |

Clés inconnues ignorées (compatibilité ascendante). Échappements JSON
complets, y compris `\uXXXX` et paires de substitution.

## Audio

MP3 **mono, CBR** (64 kbit/s, 44,1 kHz par défaut), **sans** étiquette ID3
ni trame Xing/Info. Le CBR permet un saut exact par calcul d'offset sans
table d'index. Le décodeur sait néanmoins sauter un ID3v2 et ignorer une
trame Info.

## Couverture

BMP 320×240, 16 bits RGB565 (BI_BITFIELDS), produit par FFmpeg
(`-pix_fmt rgb565le`), avec bandes noires pour conserver les proportions.
Format directement transférable vers un écran SPI 16 bits, ligne par ligne,
sans décodeur d'image. Taille : ~150 Ko.

## Progression (`/system/progress.a|b`)

Image binaire little-endian de taille fixe
(`OL_PROGRESS_IMAGE_SIZE` = 16 + 64 × 44 + 4 = 2836 octets) :

| Offset | Type | Champ |
|---|---|---|
| 0 | u32 | magic `OLPG` |
| 4 | u16 | version (1) |
| 6 | u16 | nombre d'entrées |
| 8 | u32 | numéro de séquence (0 = jamais écrit) |
| 12 | u32 | compteur d'usage (LRU) |
| 16 | 64 × 44 o | `{id[32], u16 chapitre, u16 réservé, u32 position_ms, u32 stamp}` |
| fin−4 | u32 | CRC-32 (zlib) de tout ce qui précède |

Voir [ADR 0005](../decisions/0005-persistance-progression.md).
