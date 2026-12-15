# Architecture logicielle

## Couches

```
┌───────────────────────────────────────────────────────────────┐
│ firmware/app/  — logique applicative, C11, AUCUNE dépendance   │
│   sys/ (app manager), apps/ (audiobooks, settings)            │
│   ui/ (navigation)  player/ (machine à états, minuterie)       │
│   library/ (metadata.json, inventaire)  progress/ (A/B + CRC)  │
│   input/ (anti-rebond, encodeur)  audio/ (minimp3, PCM→DAC)    │
├──────────────────────────── ports ─────────────────────────────┤
│ firmware/hal/  ol_fs.h ; ports déclarés dans les modules :     │
│   ol_audio_port_t (player), ol_slot_store_t (progress)         │
├──────────────────────────────┬────────────────────────────────┤
│ Cible STM32                  │ Hôte (tests, simulateur)        │
│ firmware/drivers/ (à venir : │ simulator/ports/host_ports.c    │
│  SD/FatFs, DAC, écran SPI,   │  FS POSIX, stockage A/B mémoire │
│  boutons, ADC, UART)         │  avec coupure simulée, audio    │
│ firmware/bsp/stm32f7/        │  simulé                         │
│  (registres CMSIS)           │                                 │
│ firmware/boards/lunii-vX/    │                                 │
│  (brochage, main)            │                                 │
└──────────────────────────────┴────────────────────────────────┘
esp32/ (phase 3-4) : réseau, Audiobookshelf ; dialogue avec le STM32
via shared/protocol/ (à définir, docs/protocols/stm32-esp32.md).
```

Règles :
- `firmware/app/` n'inclut **jamais** d'en-tête CMSIS/HAL/FatFs.
- Aucune allocation dynamique ; tailles bornées par `core/ol_common.h`.
- Toute différence entre générations vit dans `firmware/boards/` (brochage)
  ou dans un pilote ; la logique applicative est commune.
- Chaque port a une implémentation desktop pour les tests.

## Application lifecycle (ADR 0010, step 1)

The portable system core selects one foreground app from a constant table,
checks its required capabilities and lends it a statically sized, aligned
union for its state. A switch suspends and closes the old app before
initializing and activating the next. Long HOME opens settings. Returning
restores the audiobook screen and selection. Playback continues in the
resident player service while settings is open.

The core owns volume, sleep expiry, power events, progress writes and redraw
requests. Each frame uses the foreground app's band renderer. The first
Progress follows ADR 0005: explicit events (pause, seek, chapter change,
sleep timer, low battery, shutdown) are written immediately; periodic
updates and retries after a failed write are limited to one attempt per
30 seconds. A power cut during playback loses at most that interval. The simulators enter this core through `ol_app`.

## Flux principaux

**Démarrage** : `ol_app_init` → chargement de la progression (emplacement
A/B le plus récent valide) → inventaire de `/audiobooks` → présélection du
dernier livre écouté (sans lecture automatique).

**Entrées** : pilote boutons/molette → échantillons bruts → `ol_buttons_update`
/ `ol_encoder_update` → `ol_event_t` → `ol_app_handle_event` → `ol_ui_handle`
(écran + action) → exécution sur le lecteur.

**Lecture** : `ol_player` pilote le port audio (ouvrir/démarrer/pause/
position). Sur cible, le port audio enchaînera : FatFs → `ol_mp3` (minimp3)
→ `ol_pcm_to_dac12` → DMA → DAC cadencé par TIM6 (comme le firmware
d'origine).

## Choix d'exécution

Boucle principale coopérative (« super-loop ») + interruptions/DMA pour
l'audio, sans RTOS au départ (ADR 0003). La logique applicative est
non bloquante et ne dépend pas d'un ordonnanceur, ce qui laisse la porte
ouverte à FreeRTOS si le Wi-Fi (V3) le justifie.

Voir aussi : [storage-format.md](storage-format.md),
[ui-navigation.md](ui-navigation.md), [docs/decisions/](../decisions/).

## Rendu par bandes

Les quatre écrans partagent une surface logique de 320 × 240 pixels RGB565.
L'appelant prête à `ol_render_frame` un tampon de 320 × *h* pixels. Les
coordonnées du texte, des rectangles et des couvertures sont absolues.
Chaque primitive limite ses écritures aux lignes de la bande courante.
Le lecteur échantillonne la position audio une fois par image pour que la
barre et le temps affiché concordent.

Le rappel `flush` reçoit les lignes de haut en bas et doit avoir consommé
leurs pixels avant son retour. SDL copie chaque bande de 20 lignes dans
sa texture. Cela représente 12 800 octets de tampon de rendu. Le lecteur
BMP utilise en plus une ligne de 640 octets au maximum. Il vérifie le
format et la longueur du fichier à l'ouverture, puis utilise `read_at`
pour lire les lignes dans l'ordre d'affichage. La vignette prélève un
pixel et une ligne sur deux. Une couverture absente ou invalide laisse
place aux initiales du livre. Le transfert vers l'écran physique reste à
implémenter.
