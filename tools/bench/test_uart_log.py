# SPDX-License-Identifier: GPL-3.0-only
import io
import os
from pathlib import Path
import pty
import select
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import uart_log


class UartTests(unittest.TestCase):
    def test_score_and_lines(self):
        self.assertGreater(uart_log.score("état\r\n".encode()), uart_log.score(b"\xffx\x00"))
        self.assertEqual(uart_log.score(b""), 0)
        out = io.StringIO()
        lines = uart_log.Lines(out)
        for part in [b"boot\r", b"\n\xc3", b"\xa9tat\nbad\xff\r"]:
            lines.feed(part)
        self.assertEqual([x.split("] ")[1] for x in out.getvalue().splitlines()],
                         ["boot", "état", "bad\ufffd"])

    def test_rate_selection(self):
        from contextlib import nullcontext
        def chunk(rate, _timeout):
            return (b"OpenLunii " if rate == 460800 else b"\xff") * 4096
        with patch.object(uart_log, "connection", side_effect=lambda _, rate: nullcontext(rate)) as port:
            with patch.object(uart_log, "read_chunk", side_effect=chunk):
                self.assertEqual(uart_log.autobaud("fixture"), 460800)
            self.assertEqual([c.args[1] for c in port.call_args_list], list(uart_log.RATES))

    def test_capture_cli_posix_fallback(self):
        master, slave = pty.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "console.log"
            with subprocess.Popen([sys.executable, "-S", uart_log.__file__, "--port", os.ttyname(slave),
                                   "--seconds", "0.5", "--send", "s", "--output", str(path)]) as proc:
                self.assertTrue(select.select([master], [], [], 3)[0])
                self.assertEqual(os.read(master, 1), b"s")
                os.write(master, b"[     12 ms] PA3  0 -> 1\r\npartial")
                self.assertEqual(proc.wait(timeout=3), 0)
            self.assertRegex(path.read_text(), r"(?m)^\[\d{4}-.*?\] \[     12 ms\] PA3  0 -> 1\n\[.*?\] partial\n$")
