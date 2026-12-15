#!/usr/bin/env python3
"""Analyse et empaquetage d'images firmware « fa.bin » pour Lunii V2.

CONTEXTE (sources : Lunii.RE, ANALYSIS.md, commit 95ac487)
  - Le bootloader V2 (flash interne) installe /fa.bin depuis la carte SD au
    démarrage, uniquement si l'USB est branché, après vérification d'un CRC.
  - Le firmware principal s'exécute depuis la QSPI à 0x90000000.
  - À l'offset 0x400 de l'image : un mot de 32 bits désignant l'emplacement
    du CRC (« Firmware CRC offset »).

HYPOTHÈSES NON VÉRIFIÉES (aucune image V2 officielle n'est disponible dans
les dépôts de référence) :
  - l'algorithme exact du CRC (le bootloader initialise le périphérique CRC
    matériel du STM32, d'où le candidat « stm32_hw ») ;
  - la plage couverte et la nature (absolue/relative) du mot à 0x400.

D'où la règle de sécurité appliquée ici : `pack` REFUSE de produire une image
tant que `analyze` n'a pas identifié un algorithme unique sur une image
officielle fournie avec --reference. Ce script n'écrit jamais sur la carte SD
ni sur l'appareil : la copie de fa.bin reste un geste manuel et réfléchi.

Usage :
  lunii_fw_v2.py analyze <fa.bin officiel>
  lunii_fw_v2.py pack <firmware.bin> --reference <fa.bin officiel> -o <fa.bin>
"""
from __future__ import annotations

import argparse
import struct
import sys
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

QSPI_BASE = 0x90000000
CRC_PTR_OFFSET = 0x400
MAX_MAIN_FW_SIZE = 0x40000  # moitié « principale » de la QSPI V2 de 512 Ko


# --- Algorithmes candidats ------------------------------------------------

def _crc32_mpeg2_bytes(data: bytes) -> int:
    crc = 0xFFFFFFFF
    for b in data:
        crc ^= b << 24
        for _ in range(8):
            crc = ((crc << 1) ^ 0x04C11DB7) & 0xFFFFFFFF if crc & 0x80000000 else (crc << 1) & 0xFFFFFFFF
    return crc


def crc_stm32_hw(data: bytes) -> int:
    """Périphérique CRC du STM32 en configuration par défaut : polynôme
    0x04C11DB7, init 0xFFFFFFFF, mots de 32 bits lus en little-endian,
    traités MSB d'abord, sans réflexion ni XOR final."""
    if len(data) % 4:
        data = data + b"\x00" * (4 - len(data) % 4)
    crc = 0xFFFFFFFF
    for (word,) in struct.iter_unpack("<I", data):
        crc ^= word
        for _ in range(32):
            crc = ((crc << 1) ^ 0x04C11DB7) & 0xFFFFFFFF if crc & 0x80000000 else (crc << 1) & 0xFFFFFFFF
    return crc


def crc_zlib(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def sum32(data: bytes) -> int:
    if len(data) % 4:
        data = data + b"\x00" * (4 - len(data) % 4)
    return sum(w for (w,) in struct.iter_unpack("<I", data)) & 0xFFFFFFFF


ALGORITHMS: dict[str, Callable[[bytes], int]] = {
    "stm32_hw": crc_stm32_hw,
    "crc32_zlib": crc_zlib,
    "crc32_mpeg2_bytes": _crc32_mpeg2_bytes,
    "sum32": sum32,
}


@dataclass(frozen=True)
class Layout:
    """Interprétation du mot à 0x400 : `crc_pos` = offset du CRC dans l'image."""
    name: str
    crc_pos: int


@dataclass(frozen=True)
class Match:
    algorithm: str
    layout: str
    crc_pos: int
    crc: int


def candidate_layouts(image: bytes) -> list[Layout]:
    if len(image) < CRC_PTR_OFFSET + 4:
        raise ValueError("image trop courte pour contenir le mot à 0x400")
    (ptr,) = struct.unpack_from("<I", image, CRC_PTR_OFFSET)
    rel = ptr - QSPI_BASE if ptr >= QSPI_BASE else ptr
    layouts = []
    for name, pos in (("ptr=crc", rel), ("ptr=fin, crc avant", rel - 4)):
        if CRC_PTR_OFFSET + 4 <= pos and pos + 4 <= len(image):
            layouts.append(Layout(name, pos))
    return layouts


def analyze(image: bytes) -> list[Match]:
    """Retourne toutes les combinaisons (algorithme, interprétation) qui
    expliquent le CRC stocké. Une seule combinaison = hypothèse confirmée
    sur cette image."""
    matches = []
    for lay in candidate_layouts(image):
        (stored,) = struct.unpack_from("<I", image, lay.crc_pos)
        for name, fn in ALGORITHMS.items():
            if fn(image[: lay.crc_pos]) == stored:
                matches.append(Match(name, lay.name, lay.crc_pos, stored))
    return matches


def check_vector_table(image: bytes) -> list[str]:
    """Contrôles de vraisemblance d'une image liée à 0x90000000."""
    problems = []
    sp, reset = struct.unpack_from("<II", image, 0)
    if not 0x20000000 < sp <= 0x20040000:
        problems.append(f"pointeur de pile initial 0x{sp:08x} hors RAM")
    if not reset & 1:
        problems.append("Reset_Handler sans bit Thumb")
    if not QSPI_BASE <= (reset & ~1) < QSPI_BASE + len(image):
        problems.append(f"Reset_Handler 0x{reset:08x} hors de l'image QSPI")
    return problems


def pack(firmware: bytes, reference: bytes) -> bytes:
    matches = analyze(reference)
    if len(matches) != 1:
        raise SystemExit(
            f"REFUS : {len(matches)} hypothèse(s) compatible(s) avec l'image de référence "
            "(1 exactement requise). L'algorithme n'est pas établi ; ne rien installer.")
    m = matches[0]
    problems = check_vector_table(firmware)
    if problems:
        raise SystemExit("REFUS : " + "; ".join(problems))
    img = bytearray(firmware)
    # Le firmware OpenLunii réserve le mot 0x400 (voir firmware/linker).
    if len(img) < CRC_PTR_OFFSET + 4:
        raise SystemExit("REFUS : image trop courte")
    while len(img) % 4:
        img += b"\xff"
    crc_pos = len(img)  # CRC ajouté en fin d'image
    ptr = QSPI_BASE + (crc_pos if m.layout == "ptr=crc" else crc_pos + 4)
    ref_ptr = struct.unpack_from("<I", reference, CRC_PTR_OFFSET)[0]
    if ref_ptr < QSPI_BASE:
        ptr -= QSPI_BASE  # même convention relative que l'image officielle
    struct.pack_into("<I", img, CRC_PTR_OFFSET, ptr)
    crc = ALGORITHMS[m.algorithm](bytes(img[:crc_pos]))
    img += struct.pack("<I", crc)
    if len(img) > MAX_MAIN_FW_SIZE:
        raise SystemExit(f"REFUS : image de {len(img)} octets > {MAX_MAIN_FW_SIZE}")
    # Auto-vérification avec le même analyseur.
    if analyze(bytes(img)) != [Match(m.algorithm, m.layout, crc_pos, crc)]:
        raise SystemExit("REFUS : l'image produite ne se valide pas elle-même")
    return bytes(img)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("analyze", help="tester les hypothèses CRC sur une image officielle")
    a.add_argument("image", type=Path)
    p = sub.add_parser("pack", help="produire un fa.bin (verrouillé sans référence validée)")
    p.add_argument("firmware", type=Path, help="binaire brut lié à 0x90000000")
    p.add_argument("--reference", type=Path, required=True, help="fa.bin officiel V2")
    p.add_argument("-o", "--output", type=Path, required=True)
    args = ap.parse_args(argv)

    if args.cmd == "analyze":
        image = args.image.read_bytes()
        (ptr,) = struct.unpack_from("<I", image, CRC_PTR_OFFSET)
        print(f"taille {len(image)} octets, mot à 0x400 = 0x{ptr:08x}")
        for prob in check_vector_table(image):
            print("  table des vecteurs :", prob)
        matches = analyze(image)
        for mt in matches:
            print(f"  CORRESPONDANCE : {mt.algorithm}, {mt.layout}, CRC 0x{mt.crc:08x} à 0x{mt.crc_pos:x}")
        if not matches:
            print("  aucune hypothèse ne correspond : algorithme inconnu, NE PAS utiliser `pack`.")
        return 0 if len(matches) == 1 else 1

    out = pack(args.firmware.read_bytes(), args.reference.read_bytes())
    if args.output.exists():
        raise SystemExit(f"REFUS : {args.output} existe déjà")
    args.output.write_bytes(out)
    print(f"écrit {args.output} ({len(out)} octets). Rien n'a été copié sur la Lunii.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
