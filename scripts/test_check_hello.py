# SPDX-License-Identifier: GPL-3.0-only
"""Mutate synthetic ELF reports and vectors. Do not access any hardware."""
import struct
import unittest

from check_hello import BASE, FILE_LIMIT, MEM_LIMIT, STACK_TOP, check


class HelloTest(unittest.TestCase):
    def setUp(self):
        self.binary = struct.pack("<II", STACK_TOP, BASE + 0x201) + bytes(FILE_LIMIT - 8)
        self.headers = (f"Entry point {BASE + 0x201:#x}\n"
                        f" LOAD 0x1000 {BASE:#x} {BASE:#x} {FILE_LIMIT:#x} {MEM_LIMIT:#x} RWE 0x1000\n")
        self.symbols = self.table("ol_bsp_millis ol_bsp_clock_use_hsi ol_bsp_systick_init "
                                  "ol_hello_seconds")
        self.symbols += "  2: 20000201 56 FUNC WEAK DEFAULT 2 Reset_Handler\n"
        self.io = self.table("ol_gpio_enable_port ol_gpio_af ol_uart_init ol_uart_putc ol_uart_puts")

    @staticmethod
    def table(names):
        return "".join(f"  1: 20000200 4 FUNC GLOBAL DEFAULT 2 {s}\n" for s in names.split())

    def test_exact_limits(self):
        check(self.headers, self.symbols, self.binary, "watch")
        check(self.headers, self.symbols + self.io, self.binary, "uart")

    def test_reject_dependencies(self):
        for extra in ("ol_gpio_write", "ol_uart_init", "ol_bsp_watchdog_kick", "ol_app_init"):
            with self.subTest(extra=extra), self.assertRaisesRegex(ValueError, "symbol"):
                check(self.headers, self.symbols + self.table(extra), self.binary, "watch")
        with self.assertRaisesRegex(ValueError, "symbol"):
            check(self.headers, self.symbols, self.binary, "uart")

    def test_reject_unsafe_headers(self):
        for change in (self.headers * 2, "", self.headers.replace("0x20000000", "0x08000000", 1),
                       self.headers.replace("0x20000000 0x1000", "0x90000000 0x1000"),
                       self.headers.replace("0x4000", "0x4001"),
                       self.headers.replace("0x20000201", "0x20000203")):
            with self.subTest(change=change), self.assertRaises(ValueError):
                check(change, self.symbols, self.binary, "watch")

    def test_reject_wrong_handler(self):
        for changed in ("20000203", "20000200"):
            with self.assertRaisesRegex(ValueError, "Reset_Handler"):
                check(self.headers, self.symbols.replace("20000201", changed), self.binary, "watch")

    def test_reject_bad_vectors_and_lengths(self):
        for stack, reset in ((STACK_TOP, BASE + 1), (STACK_TOP - 4, BASE + 0x201),
                             (STACK_TOP, BASE + 0x200),
                             (STACK_TOP, BASE + FILE_LIMIT + 1)):
            with self.subTest(stack=stack, reset=reset), self.assertRaisesRegex(ValueError, "vector"):
                check(f"Entry point {reset:#x}\n" + self.headers, self.symbols,
                      struct.pack("<II", stack, reset) + self.binary[8:], "watch")
        with self.assertRaisesRegex(ValueError, "budget"):
            check(self.headers, self.symbols, self.binary[:-1], "watch")
        with self.assertRaisesRegex(ValueError, "budget"):
            check(self.headers.replace("0x1000", "0x1001"), self.symbols, self.binary + b"x", "watch")
