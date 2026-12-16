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
                self.assertNotIn("OL_TARGET", kwargs["env"])
                os.write(master, b"=== OpenLunii bring-up V3 ===\n")
            return 0

        with patch.dict(os.environ, {"OL_TARGET": "v2"}), \
             patch.object(session, "logged", side_effect=fake_command), \
             patch.object(session, "identify", return_value=0):
            self.assertEqual(self.invoke("bringup", "--yes", "--port", os.ttyname(slave),
                                         "--seconds", "0.3"), 0)
        self.assertTrue(select.select([master], [], [], 1)[0])
        self.assertEqual(os.read(master, 32), b"sv")
        log, = self.root.rglob("*-bringup-console.log")
        self.assertIn("=== OpenLunii bring-up V3 ===", log.read_text())

    def test_hello_only_listens(self):
        master, slave = pty.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)

        def fake_command(command, path, **kwargs):
            if session.LOADER in command:
                self.assertEqual(kwargs["env"]["OL_SKIP_IDENTIFY"], "0")
                os.write(master, b"=== OpenLunii hello (RAM, UART only) ===\r\ntick 1\r\ntick 2\r\ntick 3\r\n")
            return 0

        with patch.object(session, "logged", side_effect=fake_command), \
             patch.object(session, "identify", return_value=0) as gate:
            self.assertEqual(self.invoke("bringup", "--yes", "--port", os.ttyname(slave),
                                         "--elf", "lunii-v3-hello-ram.elf", "--seconds", "0.2"), 0)
        gate.assert_called_once()
        self.assertFalse(select.select([master], [], [], 0.1)[0])
        log, = self.root.rglob("*-hello-console.log")
        self.assertIn("tick 3", log.read_text())
        self.assertEqual(self.invoke("report"), 0)
        report = log.parent / "report.md"
        self.assertNotIn("Bannière", report.read_text())
        self.assertNotIn("Hello: expected", report.read_text())
        log.write_text(log.read_text().replace("tick 3", "tick 1"))
        self.assertEqual(self.invoke("report"), 0)
        self.assertIn("Hello: expected", report.read_text())

    def test_watch_refused_before_hardware(self):
        watch = self.root / "lunii-v3-hello-watch-ram.elf"
        watch.touch()
        alias = self.root / "alias.elf"
        alias.symlink_to(watch)
        with patch.object(session, "logged") as run, patch.object(session, "identify") as gate:
            for path in (watch, alias):
                self.assertNotEqual(self.invoke("bringup", "--elf", str(path), "--yes"), 0)
            run.assert_not_called()
            gate.assert_not_called()

    def test_v3_requires_distinct_confirmation(self):
        for answer, accepted in [("fixture", False), ("v3:fixture", True)]:
            with self.subTest(answer=answer):
                calls = []

                def fake_command(command, path, **kwargs):
                    calls.append(command)
                    return 0

                with patch.object(session, "logged", side_effect=fake_command), \
                     patch.object(session, "identify", return_value=0) as gate, \
                     patch.object(session.uart_log, "select_port", side_effect=OSError("no port")) as port, \
                     patch.object(session.sys.stdin, "isatty", return_value=True), \
                     patch("builtins.input", return_value=answer):
                    rc = session.main(["--name", "fixture", "bringup"])
                self.assertNotEqual(rc, 0)
                self.assertEqual(len(gate.call_args.args), 2)
                self.assertEqual(len(calls), 1)  # only the ELF region check ran
                # Wrong answer: cancelled before the serial port; right answer: goes on to it.
                self.assertEqual(port.call_count, 1 if accepted else 0)

    def test_partial_identity_refused(self):
        for register in ["OLREG FLASHSIZE 0x40", "OLREG FLASH_OPTCR 0xc000aafd"]:
            self.assertFalse(lunii_probe.parse_log("OLREG DBGMCU_IDCODE 0x452\n" + register).ok_for_ram)

    def test_offline_report(self):
        self.invoke("note", "Turned wheel one step")
        directory, = (self.root / "fixture").iterdir()
        (directory / "example-identity.json").write_text(json.dumps({
            "dev_id": 0x452, "rdp": 0xbb, "verdict": "fixture V3", "notes": [], "reasons": []}))
        (directory / "example-bringup-console.log").write_text("[  10 ms] PD12 1 -> 0\n")
        self.assertEqual(self.invoke("report"), 0)
        report = (directory / "report.md").read_text()
        for value in ["fixture V3", "Turned wheel one step", "PD12", "Bannière", "example-bringup-console.log"]:
            self.assertIn(value, report)
        self.assertIn("PD12,1,0", (directory / "gpio.csv").read_text())
