# Dépannage

Format : symptôme → cause → solution, avec date.

## Développement hôte

- **`make test` échoue sur `strtok_r`/`strnlen` non déclarés (Linux)** →
  C11 strict sous glibc → `_POSIX_C_SOURCE=200809L` est défini par
  `CMakeLists.txt` (2026-12-15).
- **Test MP3 : fréquence mesurée fausse** → le comptage naïf des passages
  par zéro est perturbé par le bruit de quantification et par le silence de
  délai de l'encodeur → hystérésis et mesure entre premier et dernier
  passage (2026-12-15).

## Firmware

- **`logf` en conflit avec la fonction mathématique** : ne pas nommer une
  fonction comme une fonction de la libc (2026-12-15).
- **`undefined reference to _sbrk` à l'édition de liens** : les stubs
  système d'une bibliothèque statique ne sont pas retenus ; le BSP est une
  bibliothèque `OBJECT` (2026-12-15).

## Bench diagnostics

Run `make bench-report NAME=v2-a` for the latest session. To inspect individual files offline, use
`python3 tools/bench/diagnose.py --log identify.log --probe identity.json --console console.log --after-run --csv gpio.csv`.
Use `--after-run` only for a capture covering a RAM launch. Use repeated `--log` arguments for OpenOCD and backup transcripts.

| Evidence | First check |
| --- | --- |
| `open failed` or `no device found` | Inspect probe USB connection, driver and permissions. |
| `init mode failed` or `DAP transaction stalled` | Check target power, shared ground and SWD contacts. Reduce adapter speed on retry. |
| Target voltage warning or reading below 2.7 V | Check battery and measure target 3V3 relative to GND. |
| Unexpected DEV_ID or RDP | Stop. Check the board model and the identity log. Leave protection settings alone. |
| Halt timeout or previous state query failure | Check power and SWD stability. Wake the storyteller if asleep. |
| Empty or garbled UART output | Check crossed TX/RX, common ground and 115200 baud. Supply repeated traffic when testing autobaud. |
| Missing OpenLunii banner after RAM launch | Inspect the ELF and loader logs, IWDG mode and PA0/PA1 connections. Compare the time of any stock boot messages with launch time. |
| QSPI unmapped | Let the original firmware reach the home screen and repeat read-only identification without reset. |
| Backup marked INCOMPLETE | Inspect both pass logs and the manifest. Treat the backup as unusable for restoration. |

See the [first-session checklist](../development/bench-checklist.md) for wiring and capture order.
