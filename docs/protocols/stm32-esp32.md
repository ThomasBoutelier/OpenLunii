# STM32 ↔ ESP32 (Lunii V3) et faisabilité d'Audiobookshelf avec l'ESP-AT d'origine

Statut : étude documentaire (2026-12-15). Rien n'est implémenté côté
matériel ; l'abstraction réseau portable est décrite dans
[docs/architecture/network.md](../architecture/network.md).

Sources : chaînes et symboles du firmware V3 3.1.2 déchiffré (archive
Ghidra de Lunii_v3.RE, programme `fa.bin.plain`), journal de démarrage de
l'ESP32 (Lunii_v3.RE `HARDWARE_v3.md`), connaissance publique d'ESP-AT
(Espressif, Apache-2.0).

## Ce que fait le firmware d'origine

| Élément | Constat | Statut |
|---|---|---|
| Firmware ESP32 | ESP-AT (partition `at_customize`), ESP-IDF v5.0, deux partitions OTA de 1,5 Mo | DOC (journal de boot) |
| Transport | **SDIO** : « ESP32 Booted and SDIO ready », traces CMD52/CMD53, « task_esp_parser_sdio », « from sdio rx buffer », callbacks DMA `BSP_WIFI_*` | DOC (chaînes) |
| Console ESP | UART8 (PE0/PE1), journal ESP-IDF | DOC |
| Démarrage | « ESP32 Booting… » → « waiting SDIO… » → « SDIO ready » : le STM32 pilote le démarrage de l'ESP (broches EN/IO0 : INC) | DOC (chaînes) / INC (broches) |
| Commandes AT utilisées | `CWMODE`, `CWJAP`, `CWQAP`, `CWLAP`, `CWLAPOPT`, `CWSTATE`, `CWSAP`, `CIPAP`, `CIPSTART`, `CIPSEND`, `CIPCLOSE`, `CIPMODE`, `CIPMUX`, `CIPSERVER`, `CIPSTO`, `CIPSTATE`, `CIPDOMAIN`, `CIPV6`, `HTTPCLIENT`, `HTTPCPOST`, `HTTPCPUT`, `SYSSTORE`, `SYSLOG`, `SYSMSG`, `UART_CUR` ; réponses `+IPD`, `+CWJAP`, `+STA_CONNECTED`, `+DIST_STA_IP`… | DOC (chaînes) |
| HTTPS | `AT+HTTPCLIENT` avec URL `https://…`, en-têtes `Content-Type: application/json` et `User-Agent: FaHv3` ; POST/PUT JSON par `HTTPCPOST`/`HTTPCPUT` | DOC (chaînes de format) |
| Gros téléchargements | Connexion `CIPSTART` + mode transparent (`CIPMODE`, « ESP_RX_PASSTHROUGH », « exit_passthrough_and_teardown_connection ») ; écriture sur la SD par morceaux (« Download is OK total_written_size ») | DOC (chaînes) |
| Configuration Wi-Fi | Point d'accès + serveur TCP local (`CWSAP`, `CIPSERVER`, « esp_configures_softap », « esp_create_tcp_server ») ; réseaux mémorisés dans `0:/wifi.prefs` sur la SD | DOC (chaînes) |
| Bluetooth | BLUFI (provisioning Wi-Fi en BLE) actif côté ESP (« BLUFI BLE is not connected yet ») ; aucune trace d'audio Bluetooth (A2DP) | DOC (journal) / INC (A2DP) |
| Backend | `https://server-backend-prod.lunii.com/devices/%s/audiobooks/%s` : le firmware officiel télécharge déjà des livres audio | DOC (chaîne) — hors périmètre d'OpenLunii |

## Transport SDIO (à implémenter côté STM32)

Protocole « SDIO slave » de l'ESP32, documenté par Espressif (ESP-IDF
`esp_serial_slave_link`, Apache-2.0) — connaissance générale, **à valider** :

- carte SDIO à une fonction utile (fonction 1), bus 1 ou 4 bits ;
- registres de l'esclave lus/écrits par CMD52 (octet) ;
- données par CMD53 (blocs de 512 octets) : l'hôte lit un compteur de
  « jetons » (tampons libres côté ESP) avant d'émettre, et un registre de
  longueur de paquet + une interruption avant de recevoir ;
- au-dessus : le flux d'octets ESP-AT habituel (commandes `AT+…\r\n`,
  réponses `OK`/`ERROR`, messages non sollicités).

Côté STM32F730 : contrôleur SDMMC1 libre (SDMMC2 = carte SD) — broches et
câblage **INC** (à confirmer par la décompilation V3 ou au multimètre).

## Faisabilité d'Audiobookshelf sans remplacer l'ESP-AT

| Besoin ABS | Moyen ESP-AT | Évaluation |
|---|---|---|
| Connexion Wi-Fi | `CWJAP` ; réseaux déjà mémorisés par l'officiel (`wifi.prefs`, `SYSSTORE`) | Faisable |
| API JSON (connexion, bibliothèques, items, progression) | `HTTPCLIENT` (GET) / `HTTPCPOST` / `HTTPCPUT` ; en-tête `Authorization: Bearer` | Faisable (méthode PATCH de `/api/me/progress` : **non disponible** dans HTTPCLIENT, qui ne connaît que GET/POST/PUT/DELETE/HEAD → utiliser une requête HTTP brute sur socket, ou un endpoint équivalent en POST, à vérifier dans l'API ABS) |
| Réponses JSON volumineuses | `HTTPCLIENT` renvoie le corps en fragments `+HTTPCLIENT:<len>,<data>` | Faisable avec l'analyseur incrémental (`ol_http`, `ol_abs`) |
| Téléchargement de fichiers audio (100-500 Mo) | Socket `CIPSTART` (`"TCP"` ou `"SSL"`) + requête HTTP écrite par nos soins + mode transparent, reprise par en-tête `Range` | Faisable, c'est déjà ce que fait l'officiel |
| HTTPS vers un serveur auto-hébergé | `"SSL"` : vérification des certificats configurée par `AT+CIPSSLCCONF` ; certificats de l'officiel dans les partitions de l'ESP (INC) | **Incertain** : un certificat auto-signé peut être refusé ; HTTP en clair sur le réseau local reste possible |
| Débit | Wi-Fi ESP32 : quelques Mo/s en clair, ~0,5-1 Mo/s en TLS (ordre de grandeur, HYP) ; SDIO 4 bits largement suffisant ; goulet probable = écriture SD et traitement STM32 | Un livre de 10 h en MP3 64 kbit/s ≈ 290 Mo → 5 à 10 min (HYP) |
| Bluetooth | BLUFI pour configurer le Wi-Fi depuis un téléphone ; pas d'audio | Configuration possible ; casque Bluetooth **hors de portée** sans firmware ESP maison |

**Conclusion** : l'intégration d'Audiobookshelf avec l'ESP-AT d'origine
paraît **faisable** (même famille de commandes que l'usage officiel),
sans toucher au firmware de l'ESP, ce qui préserve la compatibilité avec
le système Lunii. Points à vérifier expérimentalement, dans l'ordre :

1. sauvegarder la flash de l'ESP32 (4 Mo) en lecture par UART8 + esptool,
   si le mode de démarrage est accessible ;
2. écrire le pilote SDIO hôte et obtenir `AT+GMR` (version) puis
   `AT+CMD?` (liste des commandes réellement compilées dans ce build) ;
3. tester `CIPSTART "TCP"` vers un serveur ABS local en HTTP, puis `"SSL"`.

Décision : [ADR 0009](../decisions/0009-reseau-v3-esp-at.md).
