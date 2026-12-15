#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Inventorie et vérifie une sauvegarde produite par lunii_v2_backup.sh.

  backup_manifest.py <dossier>          écrit manifest.json et contrôle
  backup_manifest.py --check <dossier>  revérifie les SHA-256 (ex. d'une copie)

Contrôles (indices, à recouper) :
  - présence et taille exacte de chaque région ;
  - option bytes (RDP, mode IWDG) ;
  - tables de vecteurs ;
  - QSPI : chaque moitié de 256 Ko doit passer le modèle du bootloader V2
    (CRC-32 au pointeur 0x400, cf. tools/firmware-flash/lunii_fw_v2.py).
Code de sortie 0 seulement si tout est cohérent.
"""
from __future__ import annotations

import hashlib
import importlib.util
import json
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RDP_LEVELS = {0xAA: "niveau 0 (aucune protection)", 0xCC: "niveau 2 (DÉFINITIF)"}
EXPECTED = {
    "internal_flash.bin": 0x10000,
    "otp.bin": 0x210,
    "uid.bin": 0x0C,
    "qspi.bin": 0x80000,
}


def _load_fw_tool():
    spec = importlib.util.spec_from_file_location(
        "lunii_fw_v2", ROOT / "tools/firmware-flash/lunii_fw_v2.py")
    mod = importlib.util.module_from_spec(spec)
    sys.modules["lunii_fw_v2"] = mod
    spec.loader.exec_module(mod)
    return mod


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


def check_vectors(data: bytes, base: int) -> tuple[bool, str]:
    if len(data) < 8:
        return False, "trop court"
    sp, reset = struct.unpack_from("<II", data, 0)
    sp_ok = 0x20000000 < sp <= 0x20040000
    reset_ok = (reset & 1) == 1 and base <= (reset & ~1) < base + max(len(data), 0x40000)
    return sp_ok and reset_ok, f"SP=0x{sp:08x}, Reset=0x{reset:08x}"


def git_revision() -> str:
    try:
        return subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short", "HEAD"],
                              capture_output=True, text=True, timeout=5).stdout.strip() or "?"
    except Exception:
        return "?"


def analyse(out: Path) -> tuple[dict, list[str]]:
    problems: list[str] = []
    files = sorted(out.glob("*.bin"))
    log = "".join(p.read_text(errors="replace") for p in out.glob("openocd.1.log"))
    manifest: dict = {
        "outil": f"OpenLunii {git_revision()}",
        "files": {p.name: {"size": p.stat().st_size, "sha256": sha256(p)} for p in files},
        "option_bytes": parse_optcr(log),
        "controles": {},
    }
    for name, size in EXPECTED.items():
        p = out / name
        if not p.exists():
            problems.append(f"{name} absent")
        elif p.stat().st_size != size:
            problems.append(f"{name} : {p.stat().st_size} octets au lieu de {size}")
    ob = manifest["option_bytes"]
    if not ob:
        problems.append("FLASH_OPTCR absent du journal")
    elif ob["rdp_byte"] != "0xaa":
        problems.append(f"RDP inattendu {ob['rdp_byte']}")

    flash = out / "internal_flash.bin"
    if flash.exists():
        ok, msg = check_vectors(flash.read_bytes(), 0x08000000)
        manifest["controles"]["flash_interne_vecteurs"] = msg
        if not ok:
            problems.append(f"flash interne : table de vecteurs suspecte ({msg})")
    qspi = out / "qspi.bin"
    if qspi.exists() and qspi.stat().st_size == EXPECTED["qspi.bin"]:
        fw = _load_fw_tool()
        data = qspi.read_bytes()
        for label, half in (("principal", data[:0x40000]), ("secours", data[0x40000:])):
            v = fw.verify(half)
            ok, msg = check_vectors(half, 0x90000000)  # les deux moitiés sont liées à 0x90000000
            manifest["controles"][f"qspi_{label}"] = {
                "crc_bootloader": "valide" if v.ok else "INVALIDE : " + "; ".join(v.reasons),
                "ptr": f"0x{v.ptr:x}",
                "crc": f"0x{v.stored_crc:08x}" if v.stored_crc is not None else None,
                "vecteurs": msg,
            }
            if not v.ok:
                problems.append(f"QSPI {label} : CRC invalide ({'; '.join(v.reasons)}) "
                                "— lecture corrompue, QSPI non mappée ou firmware déjà endommagé")
    manifest["complete"] = not problems
    manifest["problemes"] = problems
    return manifest, problems


def check(out: Path) -> int:
    man = json.loads((out / "manifest.json").read_text())
    bad = 0
    for name, info in man["files"].items():
        p = out / name
        if not p.exists():
            print(f"MANQUANT : {name}")
            bad += 1
        elif sha256(p) != info["sha256"]:
            print(f"ALTÉRÉ : {name}")
            bad += 1
        else:
            print(f"ok : {name}")
    if not man.get("complete", False):
        print("ATTENTION : cette sauvegarde était déjà marquée incomplète")
        bad += 1
    return 0 if bad == 0 else 1


def main(argv: list[str]) -> int:
    if len(argv) == 2 and argv[0] == "--check":
        return check(Path(argv[1]))
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    out = Path(argv[0])
    manifest, problems = analyse(out)
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n")
    print(json.dumps({k: manifest[k] for k in ("option_bytes", "controles")}, indent=2, ensure_ascii=False))
    for p in problems:
        print("PROBLÈME :", p)
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
