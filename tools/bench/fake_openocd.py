#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Faux OpenOCD/GDB pour tester les scripts sans matériel.

Comportement piloté par la variable OL_FAKE_SCENARIO (JSON) :
  rdp (int, défaut 0xAA), dev_id (0x452), flash_kib (64), iwdg_sw (true),
  qspi_mapped (true), truncate (nom de fichier à tronquer),
  differ (nom de fichier différent à la 2e passe), fail (code de sortie),
  corrupt_qspi (bool), flashsize_unreadable (bool : registre de taille
  illisible, comme possible sous RDP 1).
Chaque invocation ajoute ses arguments à OL_FAKE_LOG (une ligne JSON).
Invoqué sous le nom « arm-none-eabi-gdb » (OL_GDB), il se contente de
journaliser ses arguments.
"""
import json
import os
import re
import struct
import sys
import zlib
from pathlib import Path


def log_call(kind: str, args: list[str]) -> None:
    path = os.environ.get("OL_FAKE_LOG")
    if path:
        with open(path, "a") as f:
            f.write(json.dumps({"tool": kind, "args": args}) + "\n")


def fw_half(seed: int, size: int) -> bytes:
    body = bytearray((seed * 7 + i * 13) & 0xFF for i in range(size))
    struct.pack_into("<II", body, 0, 0x20040000, 0x90000201)
    struct.pack_into("<I", body, 0x400, 0x90000000 + size)
    img = bytes(body) + struct.pack("<I", zlib.crc32(bytes(body)))
    return img + b"\xff" * (0x40000 - len(img))


def region_bytes(addr: int, size: int, sc: dict) -> bytes:
    if addr == 0x90000000:
        data = fw_half(1, 0x8000) + fw_half(2, 0x6000)
        if sc.get("corrupt_qspi"):
            data = data[:0x2000] + b"\x00" + data[0x2001:]
        return data[:size]
    if addr == 0x08000000:
        d = bytearray(size)
        struct.pack_into("<II", d, 0, 0x20040000, 0x08000201)
        return bytes(d)
    return bytes((addr + i) & 0xFF for i in range(size))


def main() -> int:
    args = sys.argv[1:]
    name = Path(sys.argv[0]).name
    if "gdb" in name:
        log_call("gdb", args)
        return int(json.loads(os.environ.get("OL_FAKE_SCENARIO", "{}")).get("gdb_fail", 0))
    log_call("openocd", args)
    sc = json.loads(os.environ.get("OL_FAKE_SCENARIO", "{}"))
    cmds = [args[i + 1] for i, a in enumerate(args) if a == "-c" and i + 1 < len(args)]
    if not cmds:  # mode serveur (run-in-ram) : annoncer le port puis attendre
        print("Info : Listening on port 3333 for gdb connections", flush=True)
        import time
        time.sleep(float(sc.get("server_seconds", 2)))
        return 0
    regs = {
        0xE0042000: (0x1000 << 16) | sc.get("dev_id", 0x452),
        0x1FF07A22: sc.get("flash_kib", 64),
        0x40023C14: (sc.get("rdp", 0xAA) << 8) | (0x20 if sc.get("iwdg_sw", True) else 0) | 0xC0000000,
        0x40023C18: 0x00400080,
        0xA0001000: 1 if sc.get("qspi_mapped", True) else 0,
        0xA0001004: 18 << 16,
        0xA0001014: (3 << 26) if sc.get("qspi_mapped", True) else 0,
        0x40023838: 2,
    }
    pass_no = 2 if any(".2\"" in c for c in cmds) else 1
    for c in cmds:
        m = re.match(r'echo "(.*?)\[format 0x%08x \[read_memory 0x([0-9A-Fa-f]+) \d+ 1\]\]"$', c)
        if m:
            if int(m.group(2), 16) == 0x1FF07A22 and sc.get("flashsize_unreadable"):
                print("Error: Failed to read memory at 0x1ff07a22")
                continue
            print(f"{m.group(1)}0x{regs.get(int(m.group(2), 16), 0):08x}")
            continue
        d = re.search(r'dump_image "([^"]+)" (0x[0-9A-Fa-f]+) (0x[0-9A-Fa-f]+)', c)
        if d:
            path, addr, size = d.group(1), int(d.group(2), 16), int(d.group(3), 16)
            if c.startswith("if ") and not sc.get("qspi_mapped", True):
                print("OLWARN QSPI non mappée : lecture sautée")
                continue
            data = region_bytes(addr, size, sc)
            fname = Path(path).name.split(".bin")[0]
            if sc.get("truncate") == fname:
                data = data[: size // 2]
            if sc.get("differ") == fname and pass_no == 2:
                data = b"\x01" + data[1:]
            Path(path).write_bytes(data)
    return int(sc.get("fail", 0))


if __name__ == "__main__":
    sys.exit(main())
