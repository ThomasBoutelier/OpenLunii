# Architecture Decision Records

Format : contexte, décision, conséquences, statut. Un ADR accepté n'est pas
modifié : on le remplace par un nouvel ADR qui le rend obsolète.

| N° | Titre | Statut |
|---|---|---|
| [0001](0001-firmware-propre.md) | Écrire notre propre firmware plutôt que patcher l'officiel | Accepté |
| [0002](0002-v2-chargement-ram.md) | V2 d'abord ; premier code exécuté en RAM par SWD | Remplacé par 0014 |
| [0003](0003-bring-up-sans-rtos.md) | Bring-up sans RTOS ni HAL, registres CMSIS | Accepté |
| [0004](0004-decodeur-mp3.md) | Décodeur minimp3, MP3 mono CBR | Accepté |
| [0005](0005-persistance-progression.md) | Progression : double emplacement A/B + séquence + CRC | Accepté |
| [0006](0006-references-et-licences.md) | Usage des références sans licence ; licence du projet | Accepté (GPL-3.0-only) |
| [0007](0007-rendu-par-bandes.md) | Rendre l’interface par bandes horizontales | Accepté |
| [0008](0008-double-demarrage-v2.md) | Cohabitation firmware officiel / OpenLunii en V2 : bascule par fa.bin | Remplacé par 0014 (V2 en héritage) |
| [0009](0009-reseau-v3-esp-at.md) | Réseau V3 : ESP-AT d'origine derrière un port abstrait | Accepté |
| [0010](0010-application-architecture.md) | From an audiobook player to an application platform | Accepted |
| [0011](0011-media-library-model.md) | Media library model: audiobooks, podcasts, music | Accepted |
| [0012](0012-dual-boot-and-recovery.md) | True dual boot and install/restore without disassembly | Superseded by 0014 (V2 legacy) |
| [0013](0013-v3-development-target-ram-only.md) | V3 as development target for milestones 1–2 (RAM only, RDP 1 kept) | Accepted, amended by 0014 and 0015 |
| [0014](0014-v3-only-active-target.md) | The V3 becomes the only actively developed target; V2 and V1 become legacy | Accepted, amended by 0015 |
| [0015](0015-permanent-rules-and-phase-restrictions.md) | Permanent project rules vs restrictions of an experimentation phase | Accepted |
| [0016](0016-v3-boot-policy-model.md) | Evaluate owner-signed releases and trial boot offline | Proposed, host model only |
