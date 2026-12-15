#!/usr/bin/env python3
"""Analyse et inventorie une sauvegarde produite par lunii_v2_backup.sh.

Écrit manifest.json (SHA-256, tailles) et affiche des contrôles de
vraisemblance, sans rien modifier d'autre. Les conclusions affichées sont
des indices, pas des preuves : elles doivent être recoupées.
"""
from __future__ import annotations

import hashlib
import json
import re
import struct
import sys
from pathlib import Path

RDP_LEVELS = {0xAA: "niveau 0 (aucune protection)", 0xCC: "niveau 2 (DÉFINITIF)"}


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def parse_optcr(log: str) -> dict:
    m = re.search(r"FLASH_OPTCR\s*=\s*(0x[0-9a-fA-F]+)", log)
    if not m:
        return {}
    v = int(m.group(1), 16)
    rdp = (v >> 8) & 0xFF
    return {
        "FLASH_OPTCR": f"0x{v:08x}",
        "rdp_byte": f"0x{rdp:02x}",
        "rdp": RDP_LEVELS.get(rdp, "niveau 1 (lecture protégée)"),
        # bit 5 : IWDG_SW = 1 -> chien de garde logiciel ; 0 -> matériel (toujours actif)
        "iwdg": "logiciel" if v & (1 << 5) else "MATÉRIEL (toujours actif)",
    }


def check_vectors(data: bytes, base: int) -> str:
    """Vraisemblance d'une table de vecteurs Cortex-M au début de `data`."""
    if len(data) < 8:
        return "trop court"
    sp, reset = struct.unpack_from("<II", data, 0)
    sp_ok = 0x20000000 <= sp <= 0x20040000
    reset_ok = (reset & 1) == 1 and base <= (reset & ~1) < base + len(data)
    return f"SP=0x{sp:08x} ({'ok' if sp_ok else 'suspect'}), Reset=0x{reset:08x} ({'ok' if reset_ok else 'suspect'})"


def main(out_dir: str) -> int:
    out = Path(out_dir)
    files = sorted(p for p in out.glob("*.bin"))
    log = "".join(p.read_text(errors="replace") for p in out.glob("openocd.1.log"))
    manifest = {
        "files": {p.name: {"size": p.stat().st_size, "sha256": sha256(p)} for p in files},
        "option_bytes": parse_optcr(log),
    }
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n")

    ok = True
    print(json.dumps(manifest["option_bytes"], indent=2, ensure_ascii=False))
    flash = out / "internal_flash.bin"
    if flash.exists():
        print("flash interne :", check_vectors(flash.read_bytes(), 0x08000000))
    qspi = out / "qspi.bin"
    if qspi.exists():
        data = qspi.read_bytes()
        if data[:4] in (b"\xff\xff\xff\xff", b"\x00\x00\x00\x00"):
            print("QSPI : contenu vide/non mappé -> la QSPI n'était probablement pas en mode mémoire. "
                  "Laisser la Lunii démarrer normalement avant la sauvegarde.")
            ok = False
        else:
            print("QSPI firmware principal :", check_vectors(data[:0x40000], 0x90000000))
            print("QSPI firmware de secours :", check_vectors(data[0x40000:], 0x90040000))
            print("  (la table du secours est attendue liée à 0x90000000 si le bootloader le recopie ;"
                  " un 'suspect' ici n'est pas forcément anormal)")
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("usage : backup_manifest.py <répertoire-sauvegarde>", file=sys.stderr)
        sys.exit(2)
    sys.exit(main(sys.argv[1]))
