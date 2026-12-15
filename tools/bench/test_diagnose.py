# SPDX-License-Identifier: GPL-3.0-only
import csv
from pathlib import Path
import tempfile
import unittest

import diagnose


class DiagnosticsTests(unittest.TestCase):
    def test_openocd_and_probe_evidence(self):
        for log, fragment in [
            ("Error: open failed", "Sonde"),
            ("Error: no device found", "pilote"),
            ("init mode failed (unable to connect to the target)", "adapter speed"),
            ("Info : Target voltage: 2.691 V", "Tension"),
            ("Warn : target voltage may be too low", "Tension"),
            ("Error: DAP transaction stalled", "DAP"),
            ("Error: timed out while waiting for target halted", "Arrêt du cœur"),
            ("Error: Previous state query failed", "veille"),
            ("OLREG DBGMCU_IDCODE 0x10000449", "IDCODE"),
            ("OLREG DBGMCU_IDCODE 0x10000452\nOLREG FLASH_OPTCR 0xc000bbfd", "RDP"),
            ("OLWARN QSPI non mappée : lecture sautée", "QSPI"),
            ("INCOMPLETE", "Sauvegarde"),
            ("Sauvegarde INCOMPLÈTE", "Sauvegarde"),
        ]:
            with self.subTest(log=log):
                self.assertIn(fragment, " ".join(diagnose.diagnostics(log)))
        self.assertEqual(diagnose.diagnostics("Target voltage: 2.700 V"), [])

    def test_console(self):
        for console, fragment in [
            ("[2026-12-15T12:00:00+00:00] ", "Console vide"),
            ("\ufffd\x00\ufffd", "parasites"),
            ("Start Lunii firmware", "Démarrage Lunii"),
            ("Lunii bootloader", "Bannière OpenLunii absente"),
            ("DBGMCU IDCODE : 0x10000449 (DEV_ID 0x449)", "IDCODE"),
            ("FLASH_OPTCR : 0xc000ccfd -> RDP 0xcc", "RDP"),
        ]:
            with self.subTest(console=console):
                self.assertIn(fragment, " ".join(diagnose.diagnostics(console=console, ran=True)))
        self.assertEqual(diagnose.diagnostics(console="=== OpenLunii bring-up V2 ===", ran=True), [])
        self.assertEqual(diagnose.diagnostics(identity={"dev_id": 0x452, "rdp": 0xaa}), [])

    def test_csv_in_observation_order(self):
        data = "[2026-12-15T12:00:00Z] [     17 ms] PD10 1 -> 0\n[ 18 ms] PA3  0 -> 1\nPA3 = 0"
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "gpio.csv"
            diagnose.write_csv(path, diagnose.transitions(data))
            with path.open() as stream:
                self.assertEqual(list(csv.reader(stream)), [["pin", "from", "to"],
                                 ["PD10", "1", "0"], ["PA3", "0", "1"]])
