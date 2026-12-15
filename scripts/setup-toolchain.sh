#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Installe la toolchain ARM GNU officielle dans .toolchain/ (local au projet,
# hors Git), avec vérification SHA-256. Aucun sudo, aucune modification système.
#
# Usage : scripts/setup-toolchain.sh
# Ensuite : export PATH="$PWD/.toolchain/arm-gnu-toolchain/bin:$PATH"
#           (le Makefile le fait automatiquement)
set -euo pipefail

VERSION="14.3.rel1"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/.toolchain"

os="$(uname -s)"
arch="$(uname -m)"
case "$os-$arch" in
  Darwin-arm64)
    host="darwin-arm64"
    sha="30f4d08b219190a37cded6aa796f4549504902c53cfc3c7e044a8490b6eba1f7" ;;
  Linux-x86_64)
    host="x86_64"
    sha="8f6903f8ceb084d9227b9ef991490413014d991874a1e34074443c2a72b14dbd" ;;
  *)
    echo "Hôte $os-$arch non géré par ce script." >&2
    echo "Installez manuellement arm-none-eabi-gcc $VERSION et placez-le dans le PATH." >&2
    exit 1 ;;
esac

name="arm-gnu-toolchain-$VERSION-$host-arm-none-eabi"
url="https://developer.arm.com/-/media/Files/downloads/gnu/$VERSION/binrel/$name.tar.xz"

if [ -x "$DEST/arm-gnu-toolchain/bin/arm-none-eabi-gcc" ]; then
  echo "Toolchain déjà présente :"
  "$DEST/arm-gnu-toolchain/bin/arm-none-eabi-gcc" --version | head -1
  exit 0
fi

mkdir -p "$DEST"
archive="$DEST/$name.tar.xz"
if [ ! -f "$archive" ]; then
  echo "Téléchargement de $url"
  curl -fL --retry 3 -o "$archive.part" "$url"
  mv "$archive.part" "$archive"
fi

echo "$sha  $archive" | shasum -a 256 -c -

tar -xJf "$archive" -C "$DEST"
ln -sfn "$name" "$DEST/arm-gnu-toolchain"
# macOS : retirer l'attribut de quarantaine éventuel
if [ "$os" = "Darwin" ]; then
  xattr -dr com.apple.quarantine "$DEST/$name" 2>/dev/null || true
fi
"$DEST/arm-gnu-toolchain/bin/arm-none-eabi-gcc" --version | head -1
echo "OK. Toolchain installée dans $DEST/arm-gnu-toolchain"
