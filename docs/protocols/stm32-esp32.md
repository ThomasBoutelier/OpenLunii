# Protocole STM32 ↔ ESP32 (Lunii V3)

Statut : **étude** (phase 3). Rien n'est implémenté.

## Ce que fait le firmware d'origine (DOC, R2 + chaînes de `fa.bin.plain` 3.1.2)

- L'ESP32-MINI-1 exécute un firmware **ESP-AT** (partition `at_customize`,
  ESP-IDF v5.0-beta1, version AT « 2.5.0 » affichée au démarrage).
- Le STM32 dialogue avec lui en **SDIO** (« ESP32 Booted and SDIO ready »,
  traces CMD52/CMD53), par commandes AT (« STM32 -> ESP send_cmd() »,
  « +UART_CUR: »).
- UART8 (PE0/PE1) porte la console de l'ESP32 (journal de boot).
- L'ESP32 gère aussi un point d'accès et BLUFI (provisioning BLE).

L'hypothèse initiale du cahier des charges (« communication via UART ») est
donc **probablement inexacte pour le lien de données** ; l'UART reste une
console.

## Options pour OpenLunii

| Option | Pour | Contre |
|---|---|---|
| Garder ESP-AT d'origine, parler AT en SDIO | pas de reflash de l'ESP | pilote SDIO hôte ESP-AT à écrire ; dépend d'un firmware propriétaire ; HTTPS/JSON via AT pénible |
| **Firmware ESP-IDF maison** (Audiobookshelf côté ESP) + protocole binaire simple | l'ESP fait le réseau, le TLS, le JSON ; le STM32 reste un lecteur | reflash de l'ESP (sauvegarde de sa flash 4 Mo d'abord) ; lien physique à choisir |
| Lien UART dédié (si des broches libres relient STM32 et ESP) | simple | INC : seules les broches UART8 sont connues, et elles portent la console |

Orientation : firmware ESP-IDF maison. L'ESP télécharge les livres
**directement en fichiers** et les transmet au STM32, qui seul accède à la SD
(ou l'inverse, à étudier). Le protocole sera défini dans
`shared/protocol/` : trames binaires avec longueur, type, numéro de
séquence et CRC ; requêtes idempotentes ; reprise après coupure.

## À établir expérimentalement (V3)

1. Broches SDIO STM32 ↔ ESP (SDMMC1 ?), broches EN/BOOT de l'ESP pilotées
   par le STM32.
2. Possibilité de sauvegarder la flash de l'ESP32 (esptool via UART8 + mode
   boot) — opération en lecture.
3. Possibilité de reflasher l'ESP sans toucher au STM32.
