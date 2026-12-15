#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Garde-fou : vérifie que tous les segments chargeables (PT_LOAD) d'un ELF
ont leur adresse PHYSIQUE (= adresse écrite par `load` dans GDB/OpenOCD)
dans les plages autorisées.

Pour l'image « RAM », cela garantit qu'un chargement par SWD n'écrit jamais
en flash interne (bootloader Lunii, données de l'appareil) ni en QSPI.

Usage : check_elf_regions.py [--readelf PROG] fichier.elf 0xDEBUT-0xFIN [...]
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys


def load_segments(readelf: str, elf: str) -> list[tuple[int, int, int]]:
    out = subprocess.run([readelf, "-lW", elf], capture_output=True, text=True, check=True).stdout
    segs = []
    for line in out.splitlines():
        m = re.match(r"\s*LOAD\s+0x[0-9a-f]+\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)",
                     line)
        if m:
            vaddr, paddr, filesz = (int(m.group(i), 16) for i in (1, 2, 3))
            segs.append((vaddr, paddr, filesz))
    return segs


def parse_range(text: str) -> tuple[int, int]:
    a, b = text.split("-")
    return int(a, 0), int(b, 0)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--readelf", default="arm-none-eabi-readelf")
    ap.add_argument("elf")
    ap.add_argument("ranges", nargs="+", type=parse_range)
    args = ap.parse_args()
    segs = load_segments(args.readelf, args.elf)
    if not segs:
        print(f"ERREUR : aucun segment LOAD dans {args.elf}", file=sys.stderr)
        return 1
    bad = False
    for vaddr, paddr, filesz in segs:
        if filesz == 0:
            continue  # rien n'est écrit (ex. .bss)
        ok = any(lo <= paddr and paddr + filesz <= hi for lo, hi in args.ranges)
        if not ok:
            bad = True
            print(f"ERREUR : segment à 0x{paddr:08x} (+{filesz}) hors des plages autorisées",
                  file=sys.stderr)
    if bad:
        return 1
    print(f"check_elf_regions : OK ({len(segs)} segment(s) dans les plages autorisées)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
