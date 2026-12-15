# 0009 — Réseau V3 : conserver l'ESP-AT d'origine, derrière un port abstrait

Statut : accepté (2026-12-15)

## Contexte

Le firmware officiel V3 utilise un ESP32-MINI-1 sous ESP-AT, piloté en
SDIO, avec HTTPS (`AT+HTTPCLIENT`), sockets TLS et mode transparent pour
télécharger des livres audio (docs/protocols/stm32-esp32.md). Remplacer le
firmware de l'ESP imposerait de le reflasher (risque, perte de
compatibilité avec l'officiel) ; le garder limite les possibilités
(pas de PATCH via HTTPCLIENT, TLS à vérifier, pas d'audio Bluetooth).

## Décision

1. Première cible : **ESP-AT d'origine inchangé**, transport SDIO,
   requêtes ABS en HTTP(S) via `HTTPCLIENT` ou socket + requête HTTP brute.
2. La logique applicative ne dépend que d'un port `ol_net_port_t`
   (requêtes HTTP en flux, état Wi-Fi), avec plusieurs implémentations :
   ESP-AT/SDIO (cible), faux serveur en mémoire (tests), sockets POSIX
   (essais contre un vrai serveur depuis l'ordinateur).
3. Un firmware ESP maison n'est envisagé que si une limite bloquante est
   constatée (TLS, débit, audio Bluetooth), après sauvegarde de la flash de
   l'ESP.

## Conséquences

- Le client ABS (synchronisation, file d'attente hors ligne, reprise de
  téléchargement) est développé et testé dès maintenant sur ordinateur.
- Les requêtes doivent rester compatibles avec un transport « socket brut »
  (construction HTTP/1.1 maison, analyse incrémentale).
