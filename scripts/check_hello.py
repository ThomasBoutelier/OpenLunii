# SPDX-License-Identifier: GPL-3.0-only
"""Validate the small V3 RAM diagnostics after linking and binary conversion."""

import os
from pathlib import Path
import struct
import subprocess
import sys

BASE = 0x20000000
VECTOR_BYTES = 0x1E0  # Pinned STM32F730 startup table, 120 words.
STACK_TOP = 0x20040000
FILE_LIMIT = 4096
MEM_LIMIT = 16384


def check(headers, symbols, binary, mode):
    loads = [line.split() for line in headers.splitlines() if line.split()[:1] == ["LOAD"]]
    if len(loads) != 1:
        raise ValueError("expected one hello LOAD segment")
    vma, lma, size, memory = (int(field, 16) for field in loads[0][2:6])
    if vma != BASE or lma != BASE:
        raise ValueError("hello must start at the SRAM base")
    if not 8 <= size == len(binary) <= FILE_LIMIT or not size <= memory <= MEM_LIMIT:
        raise ValueError(f"hello budget or file size mismatch: {size=} {memory=}")
    stack, reset = struct.unpack_from("<II", binary)
    if stack != STACK_TOP or not (reset & 1 and BASE + VECTOR_BYTES <= reset < BASE + size):
        raise ValueError("unexpected initial stack or Thumb reset vector")
    if f"Entry point 0x{reset:x}" not in headers.splitlines():
        raise ValueError("reset vector disagrees with ELF entry point")
    defined = [fields for line in symbols.splitlines()
               if len(fields := line.split()) >= 8 and fields[6] != "UND"]
    handlers = [int(f[1], 16) for f in defined if f[3] == "FUNC" and f[-1] == "Reset_Handler"]
    if handlers != [reset]:
        raise ValueError("reset vector disagrees with Reset_Handler")
    names = {fields[-1] for fields in defined}
    allowed = {"ol_bsp_clock_use_hsi", "ol_bsp_millis", "ol_bsp_systick_init",
               "ol_hello_seconds"}
    if mode == "uart":
        allowed.update({"ol_gpio_enable_port", "ol_gpio_af", "ol_uart_init",
                        "ol_uart_puts", "ol_uart_putc"})
    elif mode != "watch":
        raise ValueError("unknown hello variant")
    observed = {name for name in names if name.startswith("ol_")}
    if observed != allowed:
        raise ValueError(f"hello symbol mismatch: {sorted(observed ^ allowed)}")
    return f"hello {mode}: binary {size}/{FILE_LIMIT} B, LOAD memory {memory}/{MEM_LIMIT} B"


if __name__ == "__main__":
    readelf, elf, image, variant = sys.argv[1:]
    env = dict(os.environ, LC_ALL="C")
    program = subprocess.check_output([readelf, "-lW", elf], text=True, env=env)
    table = subprocess.check_output([readelf, "-sW", elf], text=True, env=env)
    print(check(program, table, Path(image).read_bytes(), variant))
