# Dépannage

Format : symptôme → cause → solution, avec date.

## Développement hôte

- **`make test` échoue sur `strtok_r`/`strnlen` non déclarés (Linux)** →
  C11 strict sous glibc → `_POSIX_C_SOURCE=200809L` est défini par
  `CMakeLists.txt` (2026-12-15).
- **Test MP3 : fréquence mesurée fausse** → le comptage naïf des passages
  par zéro est perturbé par le bruit de quantification et par le silence de
  délai de l'encodeur → hystérésis et mesure entre premier et dernier
  passage (2026-12-15).

## Firmware

- **`logf` en conflit avec la fonction mathématique** : ne pas nommer une
  fonction comme une fonction de la libc (2026-12-15).
- **`undefined reference to _sbrk` à l'édition de liens** : les stubs
  système d'une bibliothèque statique ne sont pas retenus ; le BSP est une
  bibliothèque `OBJECT` (2026-12-15).

## Matériel

(rien encore : aucune manipulation physique effectuée)
