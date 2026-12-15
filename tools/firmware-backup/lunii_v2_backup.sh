#!/usr/bin/env bash
# Sauvegarde NON DESTRUCTIVE des mémoires d'une Lunii V2 par SWD (OpenOCD).
#
# Ce script ne fait QUE des lectures :
#   - pas de reset (connexion à chaud, le firmware Lunii tourne déjà) ;
#   - pas d'effacement, pas d'écriture flash, pas de modification des option bytes ;
#   - le cœur est mis en pause (halt) pendant la lecture puis relancé (resume).
# OpenOCD (target/stm32f7x.cfg) écrit seulement les registres de débogage
# volatils DBGMCU pour geler les chiens de garde pendant la pause : rien de
# persistant.
#
# Prérequis : sonde ST-Link reliée (SWDIO, SWCLK, GND ; voir
# docs/development/first-hardware-steps.md), Lunii ALLUMÉE normalement, avec son
# firmware d'origine démarré (la QSPI n'est lisible à 0x90000000 qu'après
# configuration par le bootloader).
#
# Usage : tools/firmware-backup/lunii_v2_backup.sh <nom-appareil>
#   ex. : tools/firmware-backup/lunii_v2_backup.sh v2-salon
set -euo pipefail

if [ $# -ne 1 ] || [[ ! "$1" =~ ^[a-zA-Z0-9_-]+$ ]]; then
  echo "usage : $0 <nom-appareil>   (lettres, chiffres, - et _)" >&2
  exit 2
fi
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/backups/$1/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT"
CFG="$ROOT/tools/firmware-flash/openocd/lunii-swd.cfg"

# Régions lues (adresse, taille, fichier). Statut : adresses confirmées par
# le manuel de référence RM0431 et les en-têtes CMSIS ; la taille de la QSPI
# V2 (512 Ko) est confirmée par source documentaire (Lunii.RE).
REGIONS=(
  "0x08000000 0x10000 internal_flash.bin"   # 64 Ko : bootloader + données appareil (SNU à 0x0800C000)
  "0x1FF07800 0x210   otp.bin"              # zone OTP (528 octets)
  "0x1FF07A10 0x0C    uid.bin"              # identifiant unique 96 bits
  "0x90000000 0x80000 qspi.bin"             # 512 Ko : firmware principal + secours
)

openocd_read() { # $1 = suffixe de passe
  # Pas de "reset" : connexion à chaud (reset_config none dans $CFG).
  local cmds=(-f "$CFG" -c "init" -c "halt")
  # Registres d'option (lecture) : RDP, IWDG matériel, etc.
  cmds+=(-c "echo \"FLASH_OPTCR  = [format 0x%08x [read_memory 0x40023C14 32 1]]\""
         -c "echo \"FLASH_OPTCR1 = [format 0x%08x [read_memory 0x40023C18 32 1]]\""
         -c "echo \"DBGMCU_IDCODE = [format 0x%08x [read_memory 0xE0042000 32 1]]\"")
  for r in "${REGIONS[@]}"; do
    set -- $r
    cmds+=(-c "dump_image \"$OUT/$3$SUFFIX\" $1 $2")
  done
  cmds+=(-c "resume" -c "shutdown")
  openocd "${cmds[@]}"
}

echo "== Passe 1"
SUFFIX=".1" openocd_read 2>&1 | tee "$OUT/openocd.1.log"
echo "== Passe 2 (contrôle de cohérence)"
SUFFIX=".2" openocd_read 2>&1 | tee "$OUT/openocd.2.log"

# Vérification : les deux passes doivent être identiques.
status=0
for r in "${REGIONS[@]}"; do
  set -- $r
  if cmp -s "$OUT/$3.1" "$OUT/$3.2"; then
    mv "$OUT/$3.1" "$OUT/$3"; rm "$OUT/$3.2"
  else
    echo "ATTENTION : $3 diffère entre les deux passes (fichiers .1/.2 conservés)" >&2
    status=1
  fi
done

python3 -I "$ROOT/tools/firmware-backup/backup_manifest.py" "$OUT" || status=1
echo "Sauvegarde dans : $OUT"
echo "Copiez ce répertoire sur un second support (hors de ce dépôt) avant toute autre manipulation."
exit $status
