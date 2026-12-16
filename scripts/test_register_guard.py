#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Source guard: hardware drivers and diagnostic firmwares must never touch
flash programming, option bytes, QSPI, RTC/backup domain, watchdog or low-power
registers (AGENTS.md safety rules). Only exception: FLASH->ACR (wait states)
in firmware/drivers/stm32f7/ol_clock.c.

Scans every .c/.h under firmware/drivers and firmware/boards (except the
bring-up firmware, which reads FLASH->OPTCR to report the RDP level)."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCANNED = [ROOT / "firmware/drivers", ROOT / "firmware/boards"]
# Read-only identification in the bring-up (prints RDP level); reviewed by hand.
EXEMPT = {"firmware/boards/lunii-v3/bringup_main.c"}
FORBIDDEN = re.compile(r"\b(QUADSPI|RTC|IWDG|WWDG|PWR|SDMMC1|FLASH)\s*->\s*(\w+)")
ACR_ONLY = "firmware/drivers/stm32f7/ol_clock.c"


def strip_comments(text):
    """Blank out /* */ and // comments, keeping line numbers."""
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def violations(text, rel):
    text = strip_comments(text)
    found = []
    for lineno, line in enumerate(text.splitlines(), 1):
        for periph, reg in FORBIDDEN.findall(line):
            if periph == "FLASH" and reg == "ACR" and rel == ACR_ONLY:
                continue
            found.append(f"{rel}:{lineno}: {periph}->{reg}")
    return found


def scan():
    found = []
    for base in SCANNED:
        for path in sorted(base.rglob("*.[ch]")):
            rel = path.relative_to(ROOT).as_posix()
            if rel not in EXEMPT:
                found += violations(path.read_text(errors="replace"), rel)
    return found


class RegisterGuardTests(unittest.TestCase):
    def test_tree_is_clean(self):
        self.assertEqual(scan(), [])

    def test_detects_forbidden_writes(self):
        for snippet in ("FLASH->KEYR = 0x45670123;", "FLASH->OPTCR |= 1;", "QUADSPI->CR = 0;",
                        "RTC->BKP0R = 1;", "IWDG->KR = 0xCCCC;", "PWR->CR1 |= 1;"):
            self.assertTrue(violations(snippet, "firmware/drivers/stm32f7/x.c"), snippet)

    def test_ignores_comments(self):
        self.assertEqual(violations("/* never FLASH->KEYR */ int x; // QUADSPI->CR", "a.c"), [])

    def test_acr_allowed_only_in_clock_driver(self):
        self.assertEqual(violations("FLASH->ACR = 3;", ACR_ONLY), [])
        self.assertTrue(violations("FLASH->ACR = 3;", "firmware/drivers/stm32f7/ol_lcd.c"))


if __name__ == "__main__":
    sys.exit(unittest.main())
