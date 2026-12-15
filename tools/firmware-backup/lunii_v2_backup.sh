#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Sauvegarde NON DESTRUCTIVE des mémoires d'une Lunii V2 par SWD (OpenOCD).
#
# Ce script ne fait QUE des lectures :
#   - identification préalable sans halt (tools/bench/lunii_probe.py) :
#     ARRÊT si le MCU n'est pas un STM32F730x8 (DEV_ID 0x452, 64 Ko) ou si
#     RDP ≠ niveau 0 ;
#   - pas de reset (connexion à chaud, le firmware Lunii tourne déjà) ;
#   - pas d'effacement, pas d'écriture flash, pas de modification des option bytes ;
#   - le cœur est mis en pause (halt) pendant la lecture puis relancé (resume).
# OpenOCD (target/stm32f7x.cfg) écrit seulement les registres de débogage
# volatils DBGMCU (gel des chiens de garde pendant la pause) : rien de persistant.
#
# La QSPI (0x90000000) n'est lue QUE si le contrôleur QUADSPI est activé en
# mode « memory-mapped » au moment de la lecture (vérifié après le halt) ;
# sinon elle est sautée et la sauvegarde est marquée INCOMPLÈTE.
#
# Prérequis : sonde ST-Link reliée (SWDIO, SWCLK, GND), Lunii ALLUMÉE
# normalement, firmware d'origine démarré, USB débranché, à l'écran d'accueil.
#
# Usage : tools/firmware-backup/lunii_v2_backup.sh <nom-appareil>
# Codes de sortie : 0 complète et vérifiée ; 1 incomplète ou incohérente ;
#                   2 erreur d'usage/sonde ; 3 appareil refusé.
set -uo pipefail

if [ $# -ne 1 ] || [[ ! "$1" =~ ^[a-zA-Z0-9_-]+$ ]]; then
  echo "usage : $0 <nom-appareil>   (lettres, chiffres, - et _)" >&2
  exit 2
fi
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
CFG="$ROOT/tools/firmware-flash/openocd/lunii-swd.cfg"
PROBE=(python3 -I "$ROOT/tools/bench/lunii_probe.py")
command -v openocd >/dev/null || { echo "openocd introuvable" >&2; exit 2; }

OUT="$ROOT/backups/$1/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT"
echo "INCOMPLÈTE : sauvegarde en cours ou interrompue" > "$OUT/INCOMPLETE"

echo "== Identification (lecture seule, sans halt)"
"${PROBE[@]}" identify --log "$OUT/identify.log" | tee "$OUT/identify.txt"
rc=${PIPESTATUS[0]}
if [ "$rc" -ne 0 ]; then
  echo "ARRÊT : appareil non reconnu ou refusé (code $rc). Rien n'a été lu au-delà des registres d'identification." >&2
  exit "$rc"
fi

# Régions lues (adresse, taille, fichier) — adresses RM0431 / CMSIS.
REGIONS=(
  "0x08000000 0x10000 internal_flash.bin"   # 64 Ko : bootloader + données appareil (SNU à 0x0800C000)
  "0x1FF07800 0x210   otp.bin"              # zone OTP (528 octets)
  "0x1FF07A10 0x0C    uid.bin"              # identifiant unique 96 bits
  "0x90000000 0x80000 qspi.bin"             # 512 Ko : firmware principal + secours
)

openocd_read() { # $1 = suffixe de passe
  local sfx=$1
  local cmds=(-f "$CFG" -c "init" -c "halt")
  cmds+=(-c "echo \"FLASH_OPTCR  = [format 0x%08x [read_memory 0x40023C14 32 1]]\""
         -c "echo \"FLASH_OPTCR1 = [format 0x%08x [read_memory 0x40023C18 32 1]]\""
         -c "echo \"DBGMCU_IDCODE = [format 0x%08x [read_memory 0xE0042000 32 1]]\"")
  local r
  for r in "${REGIONS[@]}"; do
    set -- $r
    if [ "$1" = "0x90000000" ]; then
      # QSPI : lue seulement si EN=1 et FMODE=3 (memory-mapped) APRÈS le halt.
      cmds+=(-c "if {([read_memory 0xA0001000 32 1] & 1) && ((([read_memory 0xA0001014 32 1] >> 26) & 3) == 3)} {
                   dump_image \"$OUT/$3$sfx\" $1 $2
                 } else { echo \"OLWARN QSPI non mappée : lecture sautée\" }")
    else
      cmds+=(-c "dump_image \"$OUT/$3$sfx\" $1 $2")
    fi
  done
  cmds+=(-c "resume" -c "shutdown")
  openocd "${cmds[@]}"
}

status=0
for pass in 1 2; do
  echo "== Passe $pass"
  openocd_read ".$pass" > "$OUT/openocd.$pass.log" 2>&1
  orc=$?
  cat "$OUT/openocd.$pass.log"
  if [ $orc -ne 0 ]; then
    echo "ERREUR : OpenOCD a échoué (code $orc) pendant la passe $pass." >&2
    echo "Si la Lunii semble figée : débrancher la sonde puis éteindre/rallumer (aucune donnée n'a été modifiée)." >&2
    exit 1
  fi
done

# Vérification : taille attendue ET identité entre les deux passes.
for r in "${REGIONS[@]}"; do
  set -- $r
  want=$(( $2 ))
  f1="$OUT/$3.1"; f2="$OUT/$3.2"
  if [ ! -f "$f1" ] && [ ! -f "$f2" ]; then
    echo "ATTENTION : $3 absent (région sautée)" >&2; status=1; continue
  fi
  s1=$(wc -c < "$f1" 2>/dev/null || echo 0); s2=$(wc -c < "$f2" 2>/dev/null || echo 0)
  if [ "$s1" -ne "$want" ] || [ "$s2" -ne "$want" ]; then
    echo "ATTENTION : $3 taille $s1/$s2 au lieu de $want (lecture tronquée)" >&2; status=1; continue
  fi
  if cmp -s "$f1" "$f2"; then
    mv "$f1" "$OUT/$3"; rm "$f2"
  else
    echo "ATTENTION : $3 diffère entre les deux passes (fichiers .1/.2 conservés)" >&2
    status=1
  fi
done

python3 -I "$ROOT/tools/firmware-backup/backup_manifest.py" "$OUT" || status=1
if [ $status -eq 0 ]; then
  rm -f "$OUT/INCOMPLETE"
  echo "Sauvegarde COMPLÈTE et vérifiée : $OUT"
else
  echo "INCOMPLÈTE : voir les messages ci-dessus" > "$OUT/INCOMPLETE"
  echo "Sauvegarde INCOMPLÈTE : $OUT (ne pas la considérer comme une sauvegarde valable)" >&2
fi
echo "Copiez ce répertoire sur un second support (hors de ce dépôt). Vérification ultérieure :"
echo "  python3 tools/firmware-backup/backup_manifest.py --check \"$OUT\""
exit $status
