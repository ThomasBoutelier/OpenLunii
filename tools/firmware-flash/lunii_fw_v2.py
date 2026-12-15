#!/usr/bin/env python3
"""Vérification et (préparation verrouillée d') images « fa.bin » pour Lunii V2.

MODÈLE DU BOOTLOADER V2 — établi par lecture de la décompilation du
bootloader (archive Ghidra de Lunii.RE, commit 95ac487, programme
« dump_int_flash.bin », fonction main @ 0x08005cc8) puis CONFIRMÉ hors ligne
sur les deux images officielles disponibles (principale v2.22 et secours
v2.16) : voir docs/reverse-engineering/v2-bootloader.md.

  - Mot de 32 bits à l'offset 0x400 de l'image : seuls ses 24 bits de poids
    faible sont utilisés (ptr = mot & 0xFFFFFF ; les images officielles y
    mettent l'adresse absolue 0x90xxxxxx).
  - Le CRC est stocké en little-endian à l'offset `ptr` et couvre [0, ptr).
  - Périphérique CRC : polynôme 0x04C11DB7 par défaut, init 0xFFFFFFFF,
    inversion d'entrée par mot (REV_IN=11), inversion de sortie (REV_OUT=1),
    données par mots de 32 bits, puis complément (~) par le logiciel
    → strictement équivalent au CRC-32 « zlib » sur les octets.
  - Firmware installé (QSPI) : rejeté si ptr n'est pas multiple de 4 ou si
    ptr - 0x1000 > 0x3EFFC (non signé), c.-à-d. hors [0x1000, 0x3FFFC].
  - fa.bin : refusé si sa taille ≠ ptr + 4 exactement (le fichier est
    l'image tronquée juste après le CRC), ou si le CRC est faux. Le
    bootloader SUPPRIME fa.bin après la tentative, même en cas de refus.
  - Taille maximale de fa.bin (FW_MAX_SIZE) : constante non résolue ; on
    applique ptr + 4 ≤ 0x40000 (moitié principale de la QSPI).

Statut : modèle DOC (décompilation) + EXP hors ligne (2 images officielles).
L'acceptation d'un fa.bin par un vrai bootloader n'a PAS encore été
observée sur un appareil : `prepare` reste verrouillé (voir plus bas).

Ce script n'écrit jamais sur la carte SD ni sur l'appareil.

Usage :
  lunii_fw_v2.py analyze <image>        teste toutes les hypothèses (diagnostic)
  lunii_fw_v2.py verify  <image|fa.bin> applique le modèle exact du bootloader
  lunii_fw_v2.py prepare <firmware.bin> --reference A --reference B -o X.candidate.bin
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
PTR_MASK = 0x00FFFFFF
PTR_MIN = 0x1000          # ptr - 0x1000 ≤ 0x3EFFC (non signé)
PTR_MAX = 0x3FFFC
MAX_FA_BIN_SIZE = 0x40000  # HYP prudente (FW_MAX_SIZE non résolu)


# --- Modèles de CRC ----------------------------------------------------------

def _reflect(v: int, bits: int) -> int:
    r = 0
    for _ in range(bits):
        r = (r << 1) | (v & 1)
        v >>= 1
    return r


def crc_stm32_peripheral(data: bytes, rev_in_word: bool, rev_out: bool,
                         init: int = 0xFFFFFFFF, poly: int = 0x04C11DB7) -> int:
    """Modèle du périphérique CRC STM32F7 alimenté par mots de 32 bits
    (little-endian en mémoire). REV_IN « mot » = inversion des 32 bits du mot
    d'entrée ; REV_OUT = inversion des 32 bits du résultat."""
    if len(data) % 4:
        raise ValueError("longueur non multiple de 4")
    crc = init
    for (word,) in struct.iter_unpack("<I", data):
        if rev_in_word:
            word = _reflect(word, 32)
        crc ^= word
        for _ in range(32):
            crc = ((crc << 1) ^ poly) & 0xFFFFFFFF if crc & 0x80000000 else (crc << 1) & 0xFFFFFFFF
    return _reflect(crc, 32) if rev_out else crc


def crc_lunii_v2_bootloader(data: bytes) -> int:
    """CRC tel que calculé par le bootloader V2 (configuration lue dans
    main/CRC_init) : périphérique avec REV_IN mot + REV_OUT, puis ~."""
    return ~crc_stm32_peripheral(data, rev_in_word=True, rev_out=True) & 0xFFFFFFFF


def crc_zlib(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def _crc32_mpeg2_bytes(data: bytes) -> int:
    crc = 0xFFFFFFFF
    for b in data:
        crc ^= b << 24
        for _ in range(8):
            crc = ((crc << 1) ^ 0x04C11DB7) & 0xFFFFFFFF if crc & 0x80000000 else (crc << 1) & 0xFFFFFFFF
    return crc


def crc_stm32_default(data: bytes) -> int:
    """Périphérique en configuration par défaut (sans inversion ni ~)."""
    if len(data) % 4:
        data = data + b"\x00" * (4 - len(data) % 4)
    return crc_stm32_peripheral(data, rev_in_word=False, rev_out=False)


def sum32(data: bytes) -> int:
    if len(data) % 4:
        data = data + b"\x00" * (4 - len(data) % 4)
    return sum(w for (w,) in struct.iter_unpack("<I", data)) & 0xFFFFFFFF


# Hypothèses testées par `analyze` (diagnostic). crc32_zlib est le modèle retenu.
ALGORITHMS: dict[str, Callable[[bytes], int]] = {
    "stm32_hw": crc_stm32_default,
    "crc32_zlib": crc_zlib,
    "crc32_mpeg2_bytes": _crc32_mpeg2_bytes,
    "sum32": sum32,
}


# --- Analyse exploratoire ------------------------------------------------------

@dataclass(frozen=True)
class Layout:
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
    matches = []
    for lay in candidate_layouts(image):
        (stored,) = struct.unpack_from("<I", image, lay.crc_pos)
        for name, fn in ALGORITHMS.items():
            if fn(image[: lay.crc_pos]) == stored:
                matches.append(Match(name, lay.name, lay.crc_pos, stored))
    return matches


# --- Modèle exact du bootloader ------------------------------------------------

@dataclass(frozen=True)
class Verdict:
    ok: bool
    kind: str            # "fa.bin" ou "image QSPI"
    ptr: int
    stored_crc: int | None
    computed_crc: int | None
    reasons: tuple[str, ...]


def _check_ptr(ptr: int) -> list[str]:
    r = []
    if ptr % 4:
        r.append(f"ptr 0x{ptr:x} non multiple de 4")
    if not PTR_MIN <= ptr <= PTR_MAX:
        r.append(f"ptr 0x{ptr:x} hors [0x{PTR_MIN:x}, 0x{PTR_MAX:x}]")
    return r


def verify(blob: bytes) -> Verdict:
    """Applique les règles du bootloader. Un fichier dont la taille vaut
    exactement ptr+4 est traité comme un fa.bin ; un fichier plus grand comme
    une image QSPI (ex. lecture de la moitié principale de 256 Ko)."""
    if len(blob) < 0x1000:
        return Verdict(False, "?", 0, None, None, ("moins de 4096 octets : rejeté par le bootloader",))
    ptr = struct.unpack_from("<I", blob, CRC_PTR_OFFSET)[0] & PTR_MASK
    reasons = _check_ptr(ptr)
    kind = "fa.bin" if len(blob) == ptr + 4 else "image QSPI"
    if kind == "image QSPI" and len(blob) < ptr + 4:
        reasons.append(f"fichier de {len(blob)} octets, trop court pour ptr+4 = {ptr + 4}")
    if kind == "fa.bin" and len(blob) > MAX_FA_BIN_SIZE:
        reasons.append(f"fa.bin de {len(blob)} octets > {MAX_FA_BIN_SIZE}")
    if reasons:
        return Verdict(False, kind, ptr, None, None, tuple(reasons))
    stored = struct.unpack_from("<I", blob, ptr)[0]
    computed = crc_zlib(blob[:ptr])
    if stored != computed:
        reasons.append(f"CRC stocké 0x{stored:08x} ≠ calculé 0x{computed:08x}")
    return Verdict(not reasons, kind, ptr, stored, computed, tuple(reasons))


def check_vector_table(image: bytes, size: int | None = None) -> list[str]:
    problems = []
    sp, reset = struct.unpack_from("<II", image, 0)
    if not 0x20000000 < sp <= 0x20040000:
        problems.append(f"pointeur de pile initial 0x{sp:08x} hors RAM")
    if not reset & 1:
        problems.append("Reset_Handler sans bit Thumb")
    end = QSPI_BASE + (size if size is not None else len(image))
    if not QSPI_BASE <= (reset & ~1) < end:
        problems.append(f"Reset_Handler 0x{reset:08x} hors de l'image QSPI")
    return problems


# --- Préparation (verrouillée) ------------------------------------------------

LOCK_REASON = (
    "VERROU : l'acceptation d'un fa.bin par un vrai bootloader V2 n'a pas encore été "
    "observée (restauration avec un fa.bin officiel à tester d'abord, cf. "
    "docs/development/first-hardware-steps.md). Rien n'est produit sans "
    "--j-ai-verifie-la-restauration.")


def build_image(firmware: bytes) -> bytes:
    """Construit l'image au format attendu par le bootloader (sans contrôle
    d'autorisation). Le firmware doit réserver le mot 0x400."""
    problems = check_vector_table(firmware, len(firmware) + 8)
    if problems:
        raise ValueError("; ".join(problems))
    if len(firmware) < 0x1000:
        firmware = firmware + b"\xff" * (0x1000 - len(firmware))
    img = bytearray(firmware)
    while len(img) % 4:
        img += b"\xff"
    ptr = len(img)
    if _check_ptr(ptr):
        raise ValueError("; ".join(_check_ptr(ptr)))
    struct.pack_into("<I", img, CRC_PTR_OFFSET, QSPI_BASE + ptr)
    img += struct.pack("<I", crc_zlib(bytes(img)))
    v = verify(bytes(img))
    if not v.ok or v.kind != "fa.bin":
        raise ValueError("l'image produite ne passe pas le modèle du bootloader")
    return bytes(img)


def prepare(firmware: bytes, references: list[bytes], unlocked: bool) -> bytes:
    if len(references) < 2:
        raise SystemExit("REFUS : au moins deux images officielles de référence sont requises")
    for i, ref in enumerate(references):
        v = verify(ref)
        if not v.ok:
            raise SystemExit(f"REFUS : la référence n°{i + 1} ne passe pas le modèle : {'; '.join(v.reasons)}")
    if not unlocked:
        raise SystemExit(LOCK_REASON)
    try:
        return build_image(firmware)
    except ValueError as e:
        raise SystemExit(f"REFUS : {e}")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("analyze", help="tester toutes les hypothèses CRC (diagnostic)")
    a.add_argument("image", type=Path)
    v = sub.add_parser("verify", help="appliquer le modèle exact du bootloader")
    v.add_argument("image", type=Path, nargs="+")
    p = sub.add_parser("prepare", help="préparer un candidat (verrouillé)")
    p.add_argument("firmware", type=Path, help="binaire brut lié à 0x90000000")
    p.add_argument("--reference", type=Path, action="append", default=[],
                   help="image officielle V2 (au moins deux)")
    p.add_argument("-o", "--output", type=Path, required=True)
    p.add_argument("--j-ai-verifie-la-restauration", dest="unlocked", action="store_true",
                   help=argparse.SUPPRESS)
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
            print("  aucune hypothèse ne correspond.")
        return 0 if len(matches) == 1 else 1

    if args.cmd == "verify":
        rc = 0
        for path in args.image:
            vd = verify(path.read_bytes())
            state = "ACCEPTÉ" if vd.ok else "REJETÉ"
            crc = f", CRC 0x{vd.stored_crc:08x}" if vd.stored_crc is not None else ""
            print(f"{path}: {state} ({vd.kind}, ptr 0x{vd.ptr:x}{crc})")
            for r in vd.reasons:
                print(f"  - {r}")
            rc |= 0 if vd.ok else 1
        return rc

    if not args.output.name.endswith(".candidate.bin"):
        raise SystemExit("REFUS : la sortie doit se terminer par .candidate.bin (jamais « fa.bin »)")
    if args.output.exists():
        raise SystemExit(f"REFUS : {args.output} existe déjà")
    out = prepare(args.firmware.read_bytes(), [r.read_bytes() for r in args.reference], args.unlocked)
    args.output.write_bytes(out)
    print(f"écrit {args.output} ({len(out)} octets). Rien n'a été copié sur la Lunii.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
