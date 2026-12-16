# Documentation matérielle

## Légende des statuts

Chaque information matérielle porte l'un de ces statuts. **Ne jamais
présenter une hypothèse comme un fait.**

| Statut | Signification |
|---|---|
| **DOC** | Confirmée par une source documentaire (datasheet, manuel ST, dépôt de rétro-ingénierie avec preuve : log, photo, symbole). Source citée. |
| **DOC-D** | Lu dans la décompilation du firmware officiel (archives Ghidra de Lunii.RE / Lunii_v3.RE), programme et adresse cités : la configuration logicielle est certaine, son raccordement électrique reste à confirmer. |
| **EXP** | Confirmée expérimentalement sur **notre** matériel (date, appareil, méthode). |
| **HYP** | Hypothèse (déduction d'une autre génération, d'un nom de symbole, d'une photo floue…). |
| **INC** | Inconnue. |

À ce jour (2026-12-15), **aucune information n'est EXP** : aucune
manipulation physique n'a encore été faite.

## Sommaire

- [Comparaison des générations](#comparaison-des-générations)
- [Lunii V2](legacy/lunii-v2/hardware.md) (legacy, ADR 0014)
- [Lunii V3](lunii-v3/hardware.md)
- [Lunii V1](legacy/lunii-v1/README.md) (legacy, ADR 0014)
- [Matrice GPIO et périphériques](gpio-matrix.md)
- [Cartographie mémoire et démarrage](memory-map.md)

## Comparaison des générations

| Élément | V1 | V2 | V3 | Statut / source |
|---|---|---|---|---|
| MCU principal | INC (USB VID Sonix `0x0c45`) | STM32F730Z8T6 (LQFP144) | STM32F730Z8T6 | V2/V3 DOC [R1 HARDWARE.md, R2 HARDWARE_v3.md, photos] ; V1 HYP [R3 constants.py] |
| Cœur | INC | Cortex-M7 216 MHz max, FPU SP | idem | DOC (datasheet) |
| RAM | INC | 256 Ko (DTCM 64 + SRAM1 176 + SRAM2 16) | idem | DOC (datasheet, CMSIS) |
| Flash interne | INC | 64 Ko | 64 Ko | DOC |
| Flash externe QSPI | INC | Adesto AT25SF041, 4 Mbit = **512 Ko** | Adesto AT25SF161, 16 Mbit = **2 Mo** | DOC (photos + datasheets dans R2/docs). NB : HARDWARE_v2.md écrit « 512MB » par erreur ; HARDWARE.md (R1) dit 512 Ko. |
| Stockage | INC (accès USB bas niveau) | microSD, SDMMC2 (SDIO) | microSD, SDMMC2 | DOC (log bootloader V3 « SDMMC2 init » ; symbole V2 `SDMMC2_init`) |
| Écran | INC | 320×240, couleur, interface **SPI4** probable | 320×240 | Résolution DOC (bitmaps d'origine 320×240) ; SPI4 HYP (symbole `SPI4_init`, « GPIOE – display ? ») ; contrôleur INC |
| Audio | INC | **DAC interne** STM32 → ampli PAM8019 | DAC → PAM8019 **ou** MAX9792 (détection) | DAC : DOC (symboles `DAC_init`, `TIM6_DAC_Handler` ; chaîne « MP3_DECODER: DAC Underrun » en V3) ; ampli V2 DOC (R1), V3 variantes DOC (chaînes firmware) |
| Décodage MP3 | INC | logiciel sur STM32 | logiciel | DOC (symbole `MP3_DECODER_requestPlay`) |
| NFC | INC | ST25DV04K (I2C3) | ST25DV04K | DOC (photos ; symbole `I2C3_init`) |
| Batterie | INC | Li-ion 600 mAh 503040 | idem | DOC (photos) |
| Chargeur | INC | MCP73833 | MCP73833 ou BQ25170 (détection) | V2 DOC (R1) ; V3 variantes DOC (chaîne « Charger identification ») |
| Régulateur | INC | AP7362 | AP7362 « à vérifier » | V2 DOC (R1) ; V3 HYP |
| Wi-Fi/BT | non | non | ESP32-MINI-1 (ESP-IDF 5.0, firmware ESP-AT) | DOC (log de démarrage ESP, R2) |
| Lien STM32↔ESP32 | – | – | **SDIO** (commandes AT) ; UART8 = console ESP | SDIO : DOC (chaînes « ESP32 Booted and SDIO ready », CMD52/CMD53) ; UART8 DOC (R2, log) |
| Molette principale | INC | encodeur, 4 signaux en V3 | GPIOD 10..13 | V3 DOC ; V2 HYP |
| Molette latérale | INC | potentiomètre B20K (volume, lecture ADC) | idem | photo DOC ; fonction HYP ; « measure of volume » DOC en V3 |
| Débogage | INC | SWD/JTAG actifs, RDP **niveau 0** | SWD actif, RDP **niveau 1** | DOC (R1, R2 README) |
| Vérification du firmware principal | INC | **CRC** | **ECDSA secp256r1** + chiffrement AES | DOC (R1, R2) |

Sources : voir [docs/reverse-engineering/references.md](../reverse-engineering/references.md)
(R1 = Lunii.RE, R2 = Lunii_v3.RE, R3 = Lunii.QT).
