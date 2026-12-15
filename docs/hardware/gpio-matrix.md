# Matrice GPIO et périphériques (V2 / V3)

Statuts : **DOC** / **EXP** / **HYP** / **INC** (voir [README](README.md)).
Masques V3 issus de `TM_dump_state` (R2 HARDWARE_v3.md, « Peripherals Mapping »).

Dernière mise à jour : 2026-12-15 — aucune ligne n'est encore EXP.
L'outil pour les rendre EXP est le firmware de bring-up
(`firmware/boards/lunii-v2/bringup_main.c`, explorateur GPIO passif).

## Entrées utilisateur et détections

| Fonction | V3 | Statut V3 | V2 | Statut V2 | Remarques |
|---|---|---|---|---|---|
| Bouton 1 « Maison » | PA2 (masque 0x0004) | DOC | PA2 ? | HYP | R2 attribue HOME au bouton 1 |
| Bouton 2 « Pause » | PC1 (0x0002) | DOC | PC1 ? | HYP | |
| Bouton 3 « OK » | PC13 (0x2000) | DOC | PC13 ? | HYP | |
| Molette U | PD11 (0x0800) | DOC | ? | HYP | 4 signaux « U/D/L/R » : décodage **INC** (encodeur quadrature à 2 voies + 2 contacts ? commutateur 4 positions ?) |
| Molette D | PD13 (0x2000) | DOC | ? | HYP | |
| Molette L | PD10 (0x0400) | DOC | ? | HYP | |
| Molette R | PD12 (0x1000) | DOC | ? | HYP | |
| USB branché | PB13 (0x2000) | DOC | GPIOA (R1) | DOC port / broche INC | R1 (V2) le place sur GPIOA, R2 (V3) sur GPIOB : différence réelle ou erreur, à vérifier |
| Jack casque inséré | INC (mesure analogique en V3) | DOC (chaîne « analogic measure of jack removal ») | GPIOA | DOC port (R1) / broche INC | |
| Version matérielle bit 0/1 | PD0, PD1 | DOC | GPIOD « 0x0F » | DOC (R1) | 4 bits en V2 ? |
| Bascule mode test (firmware) | PA10 | DOC (désassemblage dans R2 README) | INC | | lu par le firmware principal V3 |
| Potentiomètre volume | ADC (canal INC) | DOC (fonction) | ADC ? | HYP | « ADC_MGR_StartAcquisitionVolume » |
| Tension batterie | ADC3 (canal INC) | DOC | ADC3, GPIOF | DOC (R1 : « GPIOF – battery level ») | « Tension_Batterie : %umV » |

## Périphériques internes

| Périphérique | Usage Lunii | Broches possibles (datasheet) | Broches réelles | Statut |
|---|---|---|---|---|
| UART4 | console de débogage | PA0 TX / PA1 RX (AF8) | V3 : PA0/PA1 | V3 DOC, V2 HYP |
| UART8 | console ESP32 (V3) | PE0 RX / PE1 TX | V3 : PE0/PE1 | DOC |
| SDMMC2 | carte microSD | CK : PD6 ; D0 : PB14/PG9 ; D1 : PB15/PG10 ; D2/D3 : PB3/PB4 ou PG11/PG12 ; CMD : PD7 ou PG7 (**extraction partielle, à vérifier table 10 datasheet**) | INC | HYP |
| QUADSPI | flash externe (XIP) | CLK PB2 ; NCS PB6/PB10 ; IO0 PC9/PD11/PF8 ; IO1 PC10/PD12/PF9 ; IO2 PE2/PF7 ; IO3 PA1/PD13/PF6 | Probablement PF6–PF9 + PB2 + PB6/PB10, car PD11–13 = molette et PA1 = UART4 RX en V3 | HYP |
| SPI4 | écran (probable) | SCK PE2/PE12 ; MISO PE5/PE13 ; MOSI PE6/PE14 ; NSS PE4/PE11 | INC | HYP (symbole `SPI4_init`, « GPIOE – display ? ») |
| I2C3 | NFC ST25DV04K | SCL PA8 (ou PH7) ; SDA PC9 (ou PH8) | INC | HYP |
| DAC | sortie audio | DAC_OUT1 = **PA4**, DAC_OUT2 = **PA5** (uniques) | l'une des deux | DOC (datasheet) / canal INC |
| TIM6 | cadence du DAC | interne | – | DOC (`TIM6_DAC_Handler`) |
| TIM1 | rétroéclairage PWM ? | | INC | HYP (`TIM1_init`) |
| TIM3 | IRQ utilisée | | INC | DOC (`TIM3_Handler`) |
| ADC3 | batterie (et volume ?) | | INC | DOC (bootloader « ADC3 init ») |
| USB OTG HS (FS PHY interne) | stockage de masse | PB14/PB15 (OTG_HS_DM/DP) | INC | DOC (`OTG_HS_Handler`) — **NB** : PB14/PB15 sont aussi des candidats SDMMC2 D0/D1, donc la SD est probablement sur PG9..12 (HYP) |
| IWDG | chien de garde | – | – | DOC (`IDWG_init` dans le firmware principal V2) |
| SDMMC1 (V3) | lien SDIO vers ESP32 ? | | INC | HYP (le firmware V3 parle SDIO à l'ESP ; SDMMC2 étant la SD, l'ESP serait sur SDMMC1) |

## Broches à ne jamais reconfigurer pendant le bring-up

PA13/PA14 (SWD), PA15/PB3/PB4 (JTAG), PA0/PA1 (console), PC14/PC15 (LSE),
PH0/PH1 (HSE). En exécution depuis la QSPI (fa.bin), ajouter **toutes les
broches QSPI** (sinon plantage immédiat).

## Procédure de confirmation (rend les lignes EXP)

1. Lancer le bring-up en RAM ([first-hardware-steps](../development/first-hardware-steps.md)).
2. Pour chaque action physique (bouton, cran de molette, USB, jack,
   potentiomètre), noter les lignes `Pxn a -> b` affichées.
3. Reporter ici : broche, niveau au repos, niveau actif, date, numéro d'appareil.
