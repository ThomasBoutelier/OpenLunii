# SPDX-License-Identifier: GPL-3.0-only
import json
import os
from pathlib import Path
import pty
import select
import tempfile
import unittest
from unittest.mock import patch

import lunii_probe
import session


class SessionTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        mock = patch.object(session, "RESULTS", self.root)
        mock.start()
        self.addCleanup(mock.stop)

    def invoke(self, *args):
        return session.main(["--name", "fixture", *args])

    def test_guards(self):
        for elf, probe, confirmed, expected_calls in [(1, 0, True, 0), (0, 3, True, 1), (0, 0, False, 1)]:
            with self.subTest(elf=elf, probe=probe, confirmed=confirmed):
                with patch.object(session, "logged", return_value=elf) as run, \
                     patch.object(session, "identify", return_value=probe) as gate, \
                     patch.object(session.sys.stdin, "isatty", return_value=True), \
                     patch("builtins.input", return_value="wrong name"):
                    self.assertNotEqual(self.invoke("bringup", *(["--yes"] if confirmed else [])), 0)
                    self.assertEqual(run.call_count, 1)
                    self.assertEqual(gate.call_count, expected_calls)

    def test_successful_load_keeps_startup_output(self):
        master, slave = pty.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)

        def fake_command(command, path, **kwargs):
            if session.LOADER in command:
                self.assertEqual(kwargs["env"]["OL_SKIP_IDENTIFY"], "0")
                os.write(master, b"=== OpenLunii bring-up V2 ===\n")
            return 0

        with patch.object(session, "logged", side_effect=fake_command), \
             patch.object(session, "identify", return_value=0):
            self.assertEqual(self.invoke("bringup", "--yes", "--port", os.ttyname(slave),
                                         "--seconds", "0.3"), 0)
        self.assertTrue(select.select([master], [], [], 1)[0])
        self.assertEqual(os.read(master, 32), b"sv")
        log, = self.root.rglob("*-bringup-console.log")
        self.assertIn("=== OpenLunii bring-up V2 ===", log.read_text())

    def test_partial_identity_refused(self):
        for register in ["OLREG FLASH_OPTCR 0xc000aafd", "OLREG FLASHSIZE 0x40"]:
            self.assertFalse(lunii_probe.parse_log("OLREG DBGMCU_IDCODE 0x452\n" + register).ok_for_v2_backup)

    def test_offline_report(self):
        self.invoke("note", "Turned wheel one step")
        directory, = (self.root / "fixture").iterdir()
        (directory / "example-identity.json").write_text(json.dumps({
            "dev_id": 0x452, "rdp": 0xaa, "verdict": "fixture V2", "notes": [], "reasons": []}))
        (directory / "example-bringup-console.log").write_text("[  10 ms] PD12 1 -> 0\n")
        self.assertEqual(self.invoke("report"), 0)
        report = (directory / "report.md").read_text()
        for value in ["fixture V2", "Turned wheel one step", "PD12", "Bannière", "example-bringup-console.log"]:
            self.assertIn(value, report)
        self.assertIn("PD12,1,0", (directory / "gpio.csv").read_text())
