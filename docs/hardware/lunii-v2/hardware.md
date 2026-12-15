# Lunii V2 — matériel

Révision connue : PCB sérigraphié **« 4MV02 »** (photo `resources/pictures/v2/Board.jpg`
de R2). La révision de **vos** cartes reste à relever (voir
[first-hardware-steps](../../development/first-hardware-steps.md), étape 1).

## Composants

| Composant | Référence | Interface | Statut | Source |
|---|---|---|---|---|
| MCU | STM32F730Z8T6, LQFP144 | – | DOC | R1 HARDWARE.md ; photo STM32.jpg |
| Flash QSPI | Adesto AT25SF041 (512 Ko) | QUADSPI, mappée à 0x90000000 | DOC | R1 HARDWARE.md, photo ; R1 ANALYSIS.md « Memory layout » |
| NFC | ST25DV04K | I2C (I2C3) | DOC / I2C3 HYP | photo ; symbole `I2C3_init` (R1 SYMBOLS.md) |
| Ampli audio | PAM8019 | analogique, depuis le DAC | DOC (composant) / liaison HYP | R1 HARDWARE.md |
| Chargeur | MCP73833 | – | DOC | R1 HARDWARE.md |
| Régulateur | AP7362 (4,2 V → 3,3 V) | – | DOC | R1 HARDWARE.md |
| Batterie | Li-ion 600 mAh « 503040 » | connecteur J1 (2 broches) | DOC | photo Battery.jpg |
| Carte SD | microSD (J5) | SDMMC2 | DOC | symbole `SDMMC2_init` ; log bootloader V3 |
| Écran | 320×240, connecteur nappe | SPI4 + GPIOE | résolution DOC / bus HYP / contrôleur INC | bitmaps ; symbole `SPI4_init` |
| Quartz HSE | composant métallique près du MCU | – | présence HYP, fréquence **INC** | photo |
| Potentiomètre | « RS1 », B20K, molette latérale | ADC | HYP | photo V3 (même pièce visible sur V2) |

## Interfaces de débogage

| Interface | Détails | Statut |
|---|---|---|
| SWD/JTAG | Actif, RDP niveau 0 : dump de la flash interne possible | DOC (R1 README « JTAG is still enabled », dumps réalisés par l'auteur) |
| Points SWD/JTAG sur la V2 | **INC**. Le connecteur **J10** (7 pastilles, près de la SD) a la même forme que le connecteur JTAG documenté sur V3 (3V3, JTCK, GND, JTMS, JTRST, JTDO, JTDI) | HYP |
| Console UART | UART4 initialisée par le bootloader V2 | DOC (R1 ANALYSIS.md, « UART4 ») |
| Broches de la console | PA0 = TX, PA1 = RX en V3, sur l'en-tête **J3** (3 pastilles) ; même empreinte J3 visible sur la V2 | V3 DOC, V2 **HYP** |
| Débit de la console | 115200 bauds supposé | HYP |

## Mode test

Le firmware d'origine contient un shell de test (commandes `VBAT?`,
`BOUTONS_POUSSOIR`, `ECRAN_DAMIER`, `AUDIO_SPEAKER`, etc.) activé via la puce
NFC (R1 ANALYSIS.md « Test Mode »). Ce mode pourrait aider à vérifier le
matériel, mais son activation n'est pas documentée de façon reproductible
(« update of NFC chip ») : **non utilisé**, pour ne rien modifier sur
l'appareil.

## Inconnues principales (à lever expérimentalement)

1. Emplacement exact des points SWD et UART sur la V2.
2. Contrôleur de l'écran, broches SPI, rétroéclairage (TIM1 ? `TIM1_init`
   existe — HYP), séquence d'initialisation.
3. Broches DAC utilisées (PA4 = DAC_OUT1, PA5 = DAC_OUT2 sont les seules
   possibles sur ce MCU — DOC datasheet) et broche d'activation de l'ampli.
4. Correspondance broches ↔ boutons et molette en V2.
5. Canal ADC de la batterie et du potentiomètre.
6. Présence d'un verrou d'alimentation (broche que le MCU doit maintenir).
7. Fréquence du quartz HSE.
8. Algorithme exact du CRC de `fa.bin`.

Voir la [matrice GPIO](../gpio-matrix.md).
