#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Identification NON DESTRUCTIVE d'une Lunii par SWD, avant toute autre action.

Ne fait que des LECTURES via OpenOCD (pas de halt, pas de reset) :
  DBGMCU_IDCODE, taille flash, FLASH_OPTCR/OPTCR1, registres QUADSPI, RCC.
Puis décide si les outils OpenLunii peuvent continuer :

  - STM32F72x/73x (DEV_ID 0x452) avec 64 Ko de flash, sinon ARRÊT ;
  - cible V2 (défaut) : RDP niveau 0 (0xAA) requis pour la sauvegarde
    complète ; RDP 1 → ARRÊT ;
  - cible V3 (« --target v3 », ADR 0013, à demander explicitement) : RDP 1
    requis ; autorise SEULEMENT l'exécution en RAM (jamais de sauvegarde, de
    lecture de la flash interne ni de régression RDP) ; RDP 0 → ARRÊT
    (appareil probablement mal identifié) ; RDP 2 → ARRÊT dans tous les cas ;
  - QSPI lisible à 0x90000000 seulement si le contrôleur est activé, en
    mode « memory-mapped » (CCR.FMODE = 3) et FSIZE couvre la zone lue.

Usage :
  lunii_probe.py identify [--json] [--target v2|v3]   (exécute OpenOCD)
  lunii_probe.py parse <journal> [--target v2|v3]     (analyse un journal : tests)
Codes de sortie : 0 = appareil reconnu pour la cible (V2 : RDP 0 ; V3 : RDP 1,
RAM seulement) ; 3 = refus ; 2 = erreur.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from dataclasses import asdict, dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CFG = ROOT / "tools/firmware-flash/openocd/lunii-swd.cfg"

# Registres lus (adresse, taille en bits, nom). Adresses : RM0431 / CMSIS.
REGS = [
    (0xE0042000, 32, "DBGMCU_IDCODE"),
    (0x1FF07A22, 16, "FLASHSIZE"),
    (0x40023C14, 32, "FLASH_OPTCR"),
    (0x40023C18, 32, "FLASH_OPTCR1"),
    (0xA0001000, 32, "QUADSPI_CR"),
    (0xA0001004, 32, "QUADSPI_DCR"),
    (0xA0001014, 32, "QUADSPI_CCR"),
    (0x40023838, 32, "RCC_AHB3ENR"),
]
QSPI_BASE = 0x90000000
TARGETS = ("v2", "v3")
RDP_LEVEL0, RDP_LEVEL2 = 0xAA, 0xCC


@dataclass
class Identity:
    regs: dict[str, int] = field(default_factory=dict)
    dev_id: int | None = None
    rev_id: int | None = None
    flash_kib: int | None = None
    rdp: int | None = None
    iwdg_hw: bool | None = None
    qspi_mapped: bool = False
    qspi_size: int = 0
    verdict: str = "inconnu"
    target: str = "v2"
    ok_for_v2_backup: bool = False
    ok_for_v3_ram: bool = False
    reasons: list[str] = field(default_factory=list)
    notes: list[str] = field(default_factory=list)


def openocd_commands() -> list[str]:
    cmds = ["-f", str(CFG), "-c", "init"]
    for addr, width, name in REGS:
        cmds += ["-c", f'echo "OLREG {name} [format 0x%08x [read_memory 0x{addr:08X} {width} 1]]"']
    cmds += ["-c", "shutdown"]
    return cmds


def parse_log(text: str, target: str = "v2") -> Identity:
    if target not in TARGETS:
        raise ValueError(f"unknown target {target!r}")
    ident = Identity(target=target)
    for name, val in re.findall(r"OLREG (\w+) (0x[0-9a-fA-F]+)", text):
        ident.regs[name] = int(val, 16)
    r = ident.regs
    if "DBGMCU_IDCODE" not in r:
        ident.reasons.append("IDCODE illisible : sonde, câblage (SWDIO/SWCLK/GND) ou alimentation de la Lunii")
        ident.verdict = "non connecté"
        return ident
    ident.dev_id = r["DBGMCU_IDCODE"] & 0xFFF
    ident.rev_id = r["DBGMCU_IDCODE"] >> 16
    if ident.dev_id != 0x452:
        ident.reasons.append(f"DEV_ID 0x{ident.dev_id:03x} ≠ 0x452 (STM32F72x/73x) : MCU non reconnu")
    if "FLASHSIZE" in r:
        ident.flash_kib = r["FLASHSIZE"] & 0xFFFF
        if ident.flash_kib != 64:
            ident.reasons.append(f"flash {ident.flash_kib} Ko ≠ 64 Ko (STM32F730x8 attendu)")
    if "FLASH_OPTCR" in r:
        opt = r["FLASH_OPTCR"]
        ident.rdp = (opt >> 8) & 0xFF
        ident.iwdg_hw = not bool(opt & (1 << 5))
        if ident.iwdg_hw:
            ident.notes.append("IWDG matériel (toujours actif) : un programme en RAM doit le rafraîchir")
        if ident.rdp == RDP_LEVEL2:
            ident.reasons.append("RDP niveau 2 : débogage définitivement désactivé, ARRÊT")
        elif target == "v2" and ident.rdp != RDP_LEVEL0:
            ident.reasons.append("RDP niveau 1 (lecture protégée, V3 probable) : ARRÊT. "
                                 "Ne JAMAIS tenter de repasser en niveau 0 (effacement total).")
        elif target == "v3" and ident.rdp == RDP_LEVEL0:
            ident.reasons.append("RDP niveau 0 alors que la cible V3 est demandée : appareil "
                                 "probablement mal identifié (V2 ?), ARRÊT")
        elif target == "v3":
            ident.notes.append("RDP niveau 1 : flash interne illisible par la sonde. RAM seulement ; "
                               "ne JAMAIS repasser en niveau 0 (effacement des données uniques)")
    cr, dcr, ccr = r.get("QUADSPI_CR"), r.get("QUADSPI_DCR"), r.get("QUADSPI_CCR")
    if cr is not None and ccr is not None and dcr is not None:
        enabled = bool(cr & 1)
        fmode = (ccr >> 26) & 3
        fsize = (dcr >> 16) & 0x1F
        ident.qspi_size = 1 << (fsize + 1) if enabled else 0
        ident.qspi_mapped = enabled and fmode == 3
        if not ident.qspi_mapped:
            ident.notes.append(f"QSPI non lisible en mémoire (EN={int(enabled)}, FMODE={fmode}) : "
                               "laisser la Lunii démarrer normalement, ne pas faire de reset")
    else:
        ident.notes.append("registres QUADSPI illisibles")
    # Sous RDP 1, le registre de taille (mémoire système) peut être illisible :
    # il reste exigé pour la V2, pas pour la V3 (DEV_ID et OPTCR suffisent).
    required_regs = ("FLASHSIZE", "FLASH_OPTCR") if target == "v2" else ("FLASH_OPTCR",)
    if target == "v3" and "FLASHSIZE" not in r:
        ident.notes.append("taille de flash illisible (attendu sous RDP 1)")
    for required in required_regs:
        if required not in r:
            ident.reasons.append(f"Missing identification register: {required}")
    if ident.reasons:
        ident.verdict = "REFUS"
    elif target == "v3":
        ident.verdict = "Lunii V3 probable (STM32F730x8, RDP 1) : exécution en RAM seulement"
        ident.ok_for_v3_ram = True
    else:
        ident.verdict = "Lunii V2 probable (STM32F730x8, RDP 0)"
        ident.ok_for_v2_backup = True
    return ident


def accepted(ident: Identity) -> bool:
    """True when the device may be used for the requested target."""
    return ident.ok_for_v3_ram if ident.target == "v3" else ident.ok_for_v2_backup


def qspi_dump_size(ident: Identity, wanted: int = 0x80000) -> int:
    """Taille de QSPI qu'il est sûr de lire (0 si non mappée)."""
    if not ident.qspi_mapped:
        return 0
    return min(wanted, ident.qspi_size)


def run_identify(target: str = "v2") -> tuple[Identity, str]:
    try:
        p = subprocess.run(["openocd", *openocd_commands()], capture_output=True, text=True, timeout=30)
    except FileNotFoundError:
        raise SystemExit("openocd introuvable (brew install open-ocd)")
    except subprocess.TimeoutExpired:
        raise SystemExit("OpenOCD ne répond pas (30 s) : vérifier la sonde")
    log = p.stdout + p.stderr
    ident = parse_log(log, target)
    if p.returncode:
        ident.ok_for_v2_backup = False
        ident.ok_for_v3_ram = False
        ident.verdict = "REFUS"
        ident.reasons.append(f"OpenOCD exit status: {p.returncode}")
    return ident, log


def report(ident: Identity) -> str:
    lines = [f"verdict : {ident.verdict}"]
    if ident.dev_id is not None:
        lines.append(f"DEV_ID 0x{ident.dev_id:03x} REV 0x{ident.rev_id:04x}, flash {ident.flash_kib} Ko")
    if ident.rdp is not None:
        lines.append(f"RDP 0x{ident.rdp:02x}, IWDG {'matériel' if ident.iwdg_hw else 'logiciel'}")
    lines.append(f"QSPI mappée : {'oui' if ident.qspi_mapped else 'non'} (taille déclarée {ident.qspi_size // 1024} Ko)")
    lines += [f"REFUS : {x}" for x in ident.reasons] + [f"note : {x}" for x in ident.notes]
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    i = sub.add_parser("identify")
    i.add_argument("--json", action="store_true")
    i.add_argument("--log", type=Path, help="enregistrer le journal OpenOCD")
    i.add_argument("--target", choices=TARGETS, default="v2")
    pp = sub.add_parser("parse")
    pp.add_argument("log", type=Path)
    pp.add_argument("--json", action="store_true")
    pp.add_argument("--target", choices=TARGETS, default="v2")
    args = ap.parse_args(argv)
    if args.cmd == "identify":
        ident, log = run_identify(args.target)
        if args.log:
            args.log.write_text(log)
    else:
        ident = parse_log(args.log.read_text(errors="replace"), args.target)
    print(json.dumps(asdict(ident), indent=2, ensure_ascii=False) if args.json else report(ident))
    if ident.verdict == "non connecté":
        return 2
    return 0 if accepted(ident) else 3


if __name__ == "__main__":
    sys.exit(main())
