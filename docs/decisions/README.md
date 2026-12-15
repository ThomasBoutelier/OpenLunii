# Architecture Decision Records

Format : contexte, décision, conséquences, statut. Un ADR accepté n'est pas
modifié : on le remplace par un nouvel ADR qui le rend obsolète.

| N° | Titre | Statut |
|---|---|---|
| [0001](0001-firmware-propre.md) | Écrire notre propre firmware plutôt que patcher l'officiel | Accepté |
| [0002](0002-v2-chargement-ram.md) | V2 d'abord ; premier code exécuté en RAM par SWD | Accepté |
| [0003](0003-bring-up-sans-rtos.md) | Bring-up sans RTOS ni HAL, registres CMSIS | Accepté |
| [0004](0004-decodeur-mp3.md) | Décodeur minimp3, MP3 mono CBR | Accepté |
| [0005](0005-persistance-progression.md) | Progression : double emplacement A/B + séquence + CRC | Accepté |
| [0006](0006-references-et-licences.md) | Usage des références sans licence ; licence du projet | Proposé (licence à choisir) |
| [0007](0007-rendu-par-bandes.md) | Rendre l’interface par bandes horizontales | Accepté |
| [0008](0008-double-demarrage-v2.md) | Cohabitation firmware officiel / OpenLunii en V2 : bascule par fa.bin | Accepté pour étude |
| [0009](0009-reseau-v3-esp-at.md) | Réseau V3 : ESP-AT d'origine derrière un port abstrait | Accepté |
