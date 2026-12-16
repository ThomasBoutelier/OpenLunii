# Matrice GPIO et périphériques (V2 / V3)

Statuts : DOC, **DOC-D** (décompilation du firmware officiel : configuration
logicielle certaine, raccordement électrique à confirmer), EXP, HYP, INC —
voir [README](README.md). Preuves détaillées (adresses) :
[legacy/lunii-v2/hardware.md](legacy/lunii-v2/hardware.md). Sources V3 : firmware 3.1.2
(archive Ghidra de Lunii_v3.RE) et HARDWARE_v3.md.

Dernière mise à jour : 2026-12-15 — **aucune ligne n'est encore EXP**.
Outil de confirmation : firmware de bring-up (explorateur GPIO passif).

| Broche | V2 | V3 | Statut |
|---|---|---|---|
| PA0 / PA1 | UART4 TX / RX (AF8), console 115200 | idem | DOC-D, DOC (V3 photo) |
| PA2 | bouton Maison, actif bas, WKUP | idem | DOC-D |
| PA3 | analogique (volume ?) | ADC1_IN3 : potentiomètre de volume | DOC-D (mode) ; usage V2 INC |
| PA4 | DAC_OUT1 : sortie audio | idem | DOC-D |
| PA5 | DAC_OUT2 configuré, inutilisé | – | DOC-D |
| PA6 | – | ADC2_IN6 : retrait du jack | DOC-D (V3) |
| PA7 | jack inséré, actif haut, pull-up | ADC2_IN7 : présence du jack | DOC-D |
| PA8 | I2C3 SCL (NFC) | – (NFC passé en I2C1) | DOC-D |
| PA10 | USB présent, actif bas | testé par le bootloader V3 | DOC-D |
| PA13 / PA14 | SWDIO / SWCLK | idem | DOC (datasheet) |
| PB0 | sortie audio : 0 = haut-parleur, 1 = casque | commande ampli | DOC-D |
| PB1 | – | commande ampli MAX9792 | DOC-D (V3) |
| PB2 | QUADSPI CLK (AF9) | idem | DOC-D |
| PB6 | QUADSPI NCS (AF10) | idem | DOC-D |
| PB7 / PB8 | – | I2C1 SDA / SCL (NFC) | DOC-D (V3) |
| PB13 | USB VBUS (entrée) | USB présent, actif haut | DOC-D |
| PB14 / PB15 | USB OTG HS DM / DP (AF12) | idem | DOC-D |
| PC1 | bouton Pause, actif bas, WKUP | idem | DOC-D |
| PC2 | – | ADC3_IN12 : révision matérielle (certaines variantes) | DOC-D (V3) |
| PC4 | ampli activé (1) ; forcé à 0 avant la veille | idem (variante PAM8019) | DOC-D |
| PC5 | ampli en sourdine (1) | idem (variante PAM8019) | DOC-D |
| PC6 | – | interruption NFC | DOC-D (V3) |
| PC7 | sortie (NFC ?) | – | DOC-D |
| PC8 | interruption NFC (front montant) | SDMMC1 D0 (ESP32) | DOC-D |
| PC9 | I2C3 SDA (NFC) | SDMMC1 D1 (ESP32) | DOC-D |
| PC10 / PC11 / PC12 | – | SDMMC1 D2 / D3 / CK (ESP32) | DOC-D (V3) |
| PC13 | bouton OK, actif bas, WKUP | idem | DOC-D |
| PD0..PD3 | version matérielle (4 bits, pull-down) | PD0/PD1 version ; PD3 : 1 = ampli MAX9792, 0 = PAM8019 | DOC-D |
| PD2 | – | SDMMC1 CMD (ESP32) | DOC-D (V3) |
| PD4 | – | chargeur : 1 = BQ25170, 0 = MCP73833 | DOC-D (V3) |
| PD6 / PD7 | SDMMC2 CK / CMD (AF11) | idem | DOC-D |
| PD10..PD13 | molette (code absolu 4 bits, actif bas) | idem | DOC-D |
| PE0 / PE1 | – | UART8 RX / TX : console ESP32 | DOC-D, DOC |
| PE2 | QUADSPI IO2 (AF9) | idem | DOC-D |
| PE9 | rétroéclairage TIM1_CH1 (AF1) | idem | DOC-D |
| PE10 | sortie basse, fonction inconnue | INC | DOC-D / INC |
| PE11 | écran D/C | idem | DOC-D |
| PE12 / PE14 | SPI4 SCK / MOSI (AF5) | idem | DOC-D |
| PE13 | écran RESET (actif bas) | idem | DOC-D |
| PE15 | écran CS (actif bas) | idem | DOC-D |
| PF2 | active le pont de mesure batterie | – | DOC-D |
| PF3 | ADC3_IN9 : tension batterie | idem (moyenne glissante) | DOC-D |
| PF6 / PF8 / PF9 | QUADSPI IO3 / IO0 / IO1 | idem | DOC-D |
| PG9..PG12 | SDMMC2 D0..D3 | idem | DOC-D |
| PH0 / PH1 | quartz HSE 25 MHz | idem | DOC-D (valeur), HYP (montage) |

## Périphériques internes

| Périphérique | V2 | Statut |
|---|---|---|
| DMA1 Stream 5 ch. 7 | DAC canal 1, double tampon | DOC-D |
| DMA2 Stream 0 / 5 ch. 11 | SDMMC2 RX / TX | DOC-D |
| TIM6 | cadence du DAC | DOC-D |
| TIM1 | PWM du rétroéclairage | DOC-D |
| ADC3 | batterie | DOC-D |
| IWDG | ≈ 8 s, activé par le firmware principal | DOC-D |
| SPI4 | écran (sans DMA dans l'officiel) | DOC-D |

## Broches à ne jamais reconfigurer pendant le bring-up en RAM

PA13/PA14 (SWD), PA0/PA1 (console), PH0/PH1 (HSE), PC14/PC15 (LSE).
En exécution depuis la QSPI (fa.bin), ajouter **toutes les broches QSPI**
(PB2, PB6, PE2, PF6, PF8, PF9). L'explorateur GPIO du bring-up ne fait que
lire les entrées.

## Procédure de confirmation (rend les lignes EXP)

1. Lancer le bring-up en RAM ([first-hardware-steps](../development/first-hardware-steps.md)).
2. Pour chaque action physique, noter les lignes `Pxn a -> b` affichées.
3. Reporter ici : broche, niveau au repos, niveau actif, date, appareil.
