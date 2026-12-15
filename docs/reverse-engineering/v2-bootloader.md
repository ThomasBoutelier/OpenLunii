# Bootloader Lunii V2 — fonctionnement établi

Source : archive Ghidra `Lunii_2023_03_05.gar` de Lunii.RE (commit 95ac487),
programme « dump_int_flash.bin » (bootloader, 0x08000000), restaurée et
décompilée en mode headless (procédure : [ghidra-headless.md](ghidra-headless.md)).
Aucun code n'est recopié ici : seuls les faits (registres, constantes,
ordre des opérations) sont décrits.

Statuts : **DOC-D** = lu dans la décompilation (fonction et adresse citées) ;
**EXP-H** = confirmé expérimentalement hors ligne sur les images officielles ;
**HYP** = interprétation non vérifiée sur appareil.

## Séquence de démarrage (main @ 0x08005cc8)

| # | Étape | Statut |
|---|---|---|
| 1 | Init FPU, RCC, GPIOF/C/A/D, ADC3 (batterie), UART4 (console), périphérique CRC, QSPI (mode indirect) | DOC-D |
| 2 | Si PA10 = 1 (signification HYP : pas d'alimentation USB), mesure batterie ; sous le seuil `BATT_LOW_VOLTAGE` → message « Battery level too low » et mise en veille | DOC-D (lecture de PA10, test), HYP (sens de PA10) |
| 3 | `pwr_sleep(0)` : si le firmware a demandé l'arrêt (registre de sauvegarde RTC BKP0R ≠ 0), passage en veille | DOC-D |
| 4 | **Si `PWR_CSR1.SBF` = 0** (pas de sortie de mode STANDBY) : recherche de mise à jour (voir plus bas). Sinon : effacement du drapeau (`PWR_CR1.CSBF`) et pas de recherche | DOC-D. **Corrige** Lunii.RE (« uniquement si l'USB est branché ») : la condition lue est le bit SBF. L'extinction V2 utilise le mode STOP suivi d'un reset, pas STANDBY : SBF ne serait jamais positionné et `fa.bin` serait cherché à **chaque allumage** (HYP déduite, à vérifier) |
| 5 | Vérification du CRC du firmware principal (QSPI 0x000000) | DOC-D, EXP-H |
| 6 | Si invalide : recopie du firmware de secours vers le principal, puis reset système (SYSRESETREQ) ; le principal restauré est vérifié au démarrage suivant | DOC-D (B:08005f3c, B:08000b54) |
| 7 | QSPI en mode « memory-mapped », SysTick arrêté, MSP ← mot à 0x90000000, saut au Reset_Handler (mot à 0x90000004) | DOC-D |

Conséquence : le firmware principal démarre avec la QSPI déjà mappée ;
un programme chargé en RAM après `reset halt` (avant le bootloader) trouve
au contraire une QSPI **non configurée** : ne pas la lire sans l'initialiser.

## CRC

| Paramètre | Valeur | Statut |
|---|---|---|
| Périphérique | CRC matériel STM32 (0x40023000) | DOC-D (`CRC_init` @ 0x08000c3c) |
| Polynôme | 0x04C11DB7 (par défaut) | DOC-D (constante à 0x08000cac) |
| Valeur initiale | 0xFFFFFFFF (par défaut) | DOC-D |
| Entrée | mots de 32 bits, inversion par mot (REV_IN = 0b11, valeur 0x60) | DOC-D |
| Sortie | inversée (REV_OUT = 1, valeur 0x80) puis complémentée (`~`) par le logiciel | DOC-D |
| Équivalent | **CRC-32 standard (zlib/IEEE)** sur les octets | EXP-H : modèle bit à bit du périphérique = zlib ; vérifié sur v2.22 et v2.16 |
| Pointeur | mot à l'offset 0x400, **24 bits de poids faible** (`& 0xFFFFFF`) ; les images officielles contiennent l'adresse absolue 0x90xxxxxx | DOC-D, EXP-H |
| Plage couverte | [0, ptr) | DOC-D, EXP-H |
| Stockage du CRC | 4 octets little-endian à l'offset ptr | DOC-D, EXP-H |
| Contraintes sur ptr (principal) | multiple de 4 ; 0x1000 ≤ ptr ≤ 0x3FFFC | DOC-D (constante 0x3EFFC à 0x08005ffc) |

| Image officielle | ptr | CRC | Résultat |
|---|---|---|---|
| Principal v2.22 | 0x37410 | 0x2bdf5a8e | valide, seule hypothèse compatible |
| Secours v2.16 | 0x1dc28 | 0xc0834c67 | valide, seule hypothèse compatible |

Outil : `tools/firmware-flash/lunii_fw_v2.py verify <image>` ; tests
`tools/firmware-flash/test_lunii_fw_v2.py` (images synthétiques, plus les
images officielles si elles sont présentes localement hors Git).

## Mise à jour par `fa.bin`

| Règle | Statut |
|---|---|
| Fichier `fa.bin` à la racine de la carte SD (FatFs, SDMMC2) | DOC-D |
| Taille ≤ 0x40000 (rejet si strictement supérieure) | DOC-D (B:0800608e) |
| Taille **exactement** ptr + 4 : le fichier est l'image tronquée juste après le CRC | DOC-D |
| CRC vérifié sur le fichier **avant** tout effacement | DOC-D |
| Effacement par blocs de 64 Ko depuis l'offset 0, autant que nécessaire pour la taille du fichier (le reste de la moitié principale n'est pas effacé) | DOC-D (`erase_firmware` @ 0x08005ae4) |
| Effacement par commande 0xD8 (bloc 64 Ko), programmation par pages de 256 octets (0x02), lectures de 4 Ko ; 5 tentatives par bloc d'effacement, échec → mise en veille | DOC-D (B:080066f0, B:0800674c) |
| `fa.bin` est **supprimé** après la tentative, **même s'il a été refusé** | DOC-D |
| La moitié « secours » (0x40000-0x7FFFF) n'est jamais écrite par la mise à jour | DOC-D |

## Firmware de secours

| Règle | Statut |
|---|---|
| Lu à l'offset QSPI 0x40000 ; son pointeur est lu à 0x40400 | DOC-D (constante 0x40400) |
| Contrôle de bornes et d'alignement du pointeur uniquement : **son CRC n'est pas vérifié avant la recopie** (contrairement à ce qu'indique Lunii.RE) | DOC-D |
| Recopie de ptr + 4 octets vers la moitié principale, puis reset | DOC-D |
| L'image de secours est liée à 0x90000000 : elle est faite pour s'exécuter depuis la moitié principale | EXP-H (table des vecteurs) |
| Rôle (Lunii.RE) : mini-firmware exposant la carte SD en USB pour recharger un firmware | DOC (R1) |

## Conséquences pour OpenLunii

1. Un `fa.bin` OpenLunii est faisable sans toucher au bootloader : image
   liée à 0x90000000, mot 0x400 = 0x90000000 + ptr, CRC-32 à ptr, ≤ 0x3FFFC.
2. Récupération si le firmware OpenLunii plante : retirer la carte SD,
   y copier le `fa.bin` officiel avec un ordinateur, la remettre, provoquer
   un démarrage qui ne soit pas un réveil de veille (reset, coupure
   batterie). Le bootloader réinstalle le firmware officiel. **À tester sur
   un appareil avant tout essai** (ADR 0008).
3. Le secours n'est pas vérifié avant recopie : ne jamais écrire dans la
   moitié haute de la QSPI.
4. Toujours prévoir un chien de garde dans OpenLunii : un blocage sans
   reset empêcherait le bootloader de reprendre la main.
