#!/usr/bin/env bash
# Charge et exécute un firmware OpenLunii EN RAM par SWD, sans écrire en flash.
#
# Étapes :
#   1. vérifie que l'ELF ne contient AUCUN segment chargeable hors RAM ;
#   2. lance OpenOCD, met le cœur en pause dès le reset (avant le bootloader
#      Lunii), charge l'ELF en RAM, positionne SP/PC sur sa table de vecteurs ;
#   3. détache GDB : le programme tourne ; la console sort sur UART4.
# Un reset ou une coupure d'alimentation redémarre le firmware d'origine.
#
# Usage : tools/firmware-flash/run-in-ram.sh build/firmware/lunii-v2-bringup-ram.elf
set -euo pipefail

ELF="${1:?usage : $0 <firmware-ram.elf>}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TC="$ROOT/.toolchain/arm-gnu-toolchain/bin"
GDB="${OL_GDB:-$TC/arm-none-eabi-gdb}"
READELF="$TC/arm-none-eabi-readelf"
CFG="$ROOT/tools/firmware-flash/openocd/lunii-swd.cfg"

# 1. Garde-fou : RAM uniquement (0x20000000-0x20040000).
python3 -I "$ROOT/scripts/check_elf_regions.py" --readelf "$READELF" "$ELF" 0x20000000-0x20040000

# 2. OpenOCD en arrière-plan, arrêté à la sortie du script.
LOG="$(mktemp -t openocd-lunii)"
openocd -f "$CFG" >"$LOG" 2>&1 &
OCD=$!
trap 'kill $OCD 2>/dev/null || true; echo "journal OpenOCD : $LOG"' EXIT
for _ in $(seq 1 50); do
  grep -q "Listening on port 3333" "$LOG" && break
  kill -0 $OCD 2>/dev/null || { cat "$LOG"; echo "OpenOCD s'est arrêté (sonde ? câblage ? RDP ?)" >&2; exit 1; }
  sleep 0.1
done

"$GDB" -q -batch "$ELF" \
  -ex "target extended-remote localhost:3333" \
  -ex "monitor reset halt" \
  -ex "load" \
  -ex "set \$sp = *(unsigned int *)0x20000000" \
  -ex "set \$pc = *(unsigned int *)0x20000004" \
  -ex "info registers sp pc" \
  -ex "detach"

echo "Firmware lancé en RAM. Ouvrez la console série (115200 8N1) sur l'adaptateur UART."
