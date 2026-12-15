#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Récupère les dépendances tierces vendorisées dans firmware/third_party/,
# à des révisions épinglées. Le résultat est commité dans Git (builds
# reproductibles hors ligne) ; ce script sert à les mettre à jour de façon
# traçable. Les licences sont copiées avec chaque dépendance.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TP="$ROOT/firmware/third_party"

# dépôt | révision (commit) | licence
CMSIS_DEVICE_F7_REV="b01bc43ffe13fc8fb12cd9a4bb342fd021b80524"   # tag v1.2.9, Apache-2.0
CMSIS_5_REV="55b19837f5703e418ca37894d5745b1dc05e4c91"           # HEAD develop (5.9.x), Apache-2.0
JSMN_REV="25647e692c7906b96ffd2b05ca54c097948e879c"              # MIT
MINIMP3_REV="eeac2cfdd459f29581132419f870c55cb76c1ddc"           # CC0-1.0
FONT8X8_REV="8e279d2d864e79128e96188a6b9526cfa3fbfef9"           # domaine public
FATFS_VER="ff16"                                                  # R0.16, licence BSD 1 clause (ChaN)
FATFS_SHA256="99f7dc1f7e095356e4a9e3dbe29959090d8b948afe2bbc5441e52fdf4b85449e"

raw() { curl -fsSL "https://raw.githubusercontent.com/$1/$2/$3" -o "$4"; }

mkdir -p "$TP/cmsis_device_f7/Include" "$TP/cmsis_device_f7/Source" \
         "$TP/cmsis_core/Include" "$TP/jsmn" "$TP/minimp3" "$TP/font8x8" "$TP/fatfs"

r=STMicroelectronics/cmsis_device_f7
for f in stm32f730xx.h stm32f7xx.h system_stm32f7xx.h; do
  raw $r $CMSIS_DEVICE_F7_REV "Include/$f" "$TP/cmsis_device_f7/Include/$f"
done
raw $r $CMSIS_DEVICE_F7_REV "Source/Templates/gcc/startup_stm32f730xx.s" \
    "$TP/cmsis_device_f7/Source/startup_stm32f730xx.s"
raw $r $CMSIS_DEVICE_F7_REV "LICENSE.md" "$TP/cmsis_device_f7/LICENSE.md"

r=ARM-software/CMSIS_5
for f in core_cm7.h cmsis_compiler.h cmsis_gcc.h cmsis_version.h mpu_armv7.h cachel1_armv7.h; do
  raw $r $CMSIS_5_REV "CMSIS/Core/Include/$f" "$TP/cmsis_core/Include/$f"
done
raw $r $CMSIS_5_REV "LICENSE.txt" "$TP/cmsis_core/LICENSE.txt"

raw zserge/jsmn $JSMN_REV "jsmn.h" "$TP/jsmn/jsmn.h"
raw zserge/jsmn $JSMN_REV "LICENSE" "$TP/jsmn/LICENSE"

raw lieff/minimp3 $MINIMP3_REV "minimp3.h" "$TP/minimp3/minimp3.h"
raw lieff/minimp3 $MINIMP3_REV "LICENSE" "$TP/minimp3/LICENSE"

for f in font8x8_basic.h font8x8_latin.h font8x8_ext_latin.h font8x8_control.h README; do
  raw dhepper/font8x8 $FONT8X8_REV "$f" "$TP/font8x8/$f"
done

# FatFs : archive officielle (pas de dépôt Git amont), empreinte SHA-256 vérifiée.
# ffconf.h amont est conservé sous un autre nom : la configuration du projet
# vit dans firmware/drivers/fatfs/ffconf.h.
tmp="$(mktemp -d)"
curl -fsSL "http://elm-chan.org/fsw/ff/arc/$FATFS_VER.zip" -o "$tmp/ff.zip"
echo "$FATFS_SHA256  $tmp/ff.zip" | shasum -a 256 -c -
unzip -q -o "$tmp/ff.zip" 'source/*' -d "$tmp"
for f in ff.c ff.h diskio.h ffunicode.c 00readme.txt 00history.txt; do cp "$tmp/source/$f" "$TP/fatfs/$f"; done
cp "$tmp/source/ffconf.h" "$TP/fatfs/ffconf.h.upstream"
sed -n '1,/^\/---*\*\//p' "$TP/fatfs/ff.c" > "$TP/fatfs/LICENSE.txt"
rm -rf "$tmp"

cat > "$TP/VERSIONS.md" <<EOF
# Dépendances tierces vendorisées

Générées par \`scripts/fetch-third-party.sh\`. Ne pas modifier à la main.

| Dépendance | Source | Révision | Licence |
|---|---|---|---|
| cmsis_device_f7 | https://github.com/STMicroelectronics/cmsis_device_f7 | \`$CMSIS_DEVICE_F7_REV\` (v1.2.9) | Apache-2.0 |
| cmsis_core | https://github.com/ARM-software/CMSIS_5 | \`$CMSIS_5_REV\` | Apache-2.0 |
| jsmn | https://github.com/zserge/jsmn | \`$JSMN_REV\` | MIT |
| minimp3 | https://github.com/lieff/minimp3 | \`$MINIMP3_REV\` | CC0-1.0 |
| font8x8 | https://github.com/dhepper/font8x8 | \`$FONT8X8_REV\` | domaine public (voir README) |
| fatfs | http://elm-chan.org/fsw/ff/ | $FATFS_VER (sha256 \`$FATFS_SHA256\`) | BSD 1 clause (ChaN) |
EOF
echo "OK"
