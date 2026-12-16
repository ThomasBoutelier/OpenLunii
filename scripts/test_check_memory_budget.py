# SPDX-License-Identifier: GPL-3.0-only
import contextlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import check_memory_budget as budget
import stack_report


class MemoryBudgetTest(unittest.TestCase):
    headers = """
 LOAD 0x0 0x9000 0x9000 0x40 0x40 R E 0x100
 LOAD 0x0 0x2000 0x9050 0x10 0x30 RW 0x100
 LOAD 0x0 0x2040 0x9090 0x00 0x10 RW 0x100
"""
    link_map = """
 .text.dead 0x9000 0xff libopenlunii_app_target.a(a.c.obj)
Linker script and memory map
 .text.live
                0x9000 0x12 libopenlunii_app_target.a(a.c.obj)
 .data.font     0x2000 0x10 libopenlunii_app_target.a(b.c.obj)
 .bss.scratch   0x2010 0x20 libopenlunii_app_target.a(b.c.obj)
.ol_main_stack  0x2040 0x10
"""

    def setUp(self):
        self.spec = {
            "regions": {"QSPI": {"origin": "0x9000", "capacity": 256, "limit": 96},
                        "DTCM": {"origin": "0x2000", "capacity": 128, "limit": 80}},
            "components": {"gfx": {"objects": ["b.c.obj"], "limit": 16},
                           "app": {"objects": ["*.obj"], "limit": 18}},
            "stacks": {".ol_main_stack": 16},
            "load_regions": ["QSPI"],
        }

    def run_check(self):
        with tempfile.TemporaryDirectory() as tmp:
            layout, spec = Path(tmp) / "fw.map", Path(tmp) / "budget.json"
            layout.write_text(self.link_map)
            spec.write_text(json.dumps(self.spec))
            with patch("sys.argv", ["check", "--readelf", "reader", "fw.elf", str(layout), str(spec)]), \
                 patch("subprocess.check_output", return_value=self.headers) as reader, \
                 contextlib.redirect_stdout(io.StringIO()):
                result = budget.main()
                reader.assert_called_once_with(["reader", "-lW", "fw.elf"], text=True)
                return result

    def test_accounting(self):
        rows = budget.measure(self.headers, self.link_map, self.spec)
        self.assertEqual({name: used for name, used, _ in rows},
                         {"QSPI": 96, "DTCM": 80, "gfx": 16, "app": 18, ".ol_main_stack": 16})
        self.assertEqual(self.run_check(), 0)

    def test_caps(self):
        for group in ("regions", "components"):
            for name, spec in self.spec[group].items():
                with self.subTest(name=name):
                    spec["limit"] -= 1
                    self.assertEqual(self.run_check(), 1)
                    spec["limit"] += 1

    def test_missing_component_or_stack(self):
        for broken in ("a.c.obj", ".ol_main_stack", "0x2040 0x10"):
            with self.subTest(broken=broken), self.assertRaises(ValueError):
                budget.measure(self.headers, self.link_map.replace(broken, "missing"), self.spec)

    def test_file_backed_segment_outside_load_regions(self):
        # The .data initialiser (LMA 0x9050) lives in QSPI: allowed only there.
        self.spec["load_regions"] = ["DTCM"]
        with self.assertRaises(ValueError):
            budget.measure(self.headers, self.link_map, self.spec)
        del self.spec["load_regions"]
        with self.assertRaises(KeyError):
            budget.measure(self.headers, self.link_map, self.spec)

    def test_initializer_only_outside_load_regions(self):
        # RAM-loaded image: .data initialiser at its run address (LMA = VMA in DTCM).
        ram = self.headers.replace(" 0x2000 0x9050 ", " 0x2000 0x2000 ")
        self.spec["load_regions"] = ["QSPI", "DTCM"]
        rows = budget.measure(ram, self.link_map, self.spec)
        self.assertEqual({n: u for n, u, _ in rows}["DTCM"], 80)
        # Code segment allowed, only the initialiser is not: still refused.
        self.spec["load_regions"] = ["QSPI"]
        with self.assertRaises(ValueError):
            budget.measure(ram, self.link_map, self.spec)

    def test_call_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            graph = Path(tmp) / "sample.ci"
            graph.write_text(''.join(f'node: {{ title: "{n}" label: "{n}\\n8 bytes (static)" }}\n'
                                     for n in ("a", "b", "c", "d")) +
                             ''.join(f'edge: {{ sourcename: "{a}" targetname: "{b}" }}\n'
                                     for a, b in (("a", "b"), ("c", "c"), ("d", "__indirect_call"))))
            report = stack_report.call_paths([graph])
            self.assertIn("a: 16 bytes via a -> b", report)
            self.assertIn("c: unbounded (recursion)", report)
            self.assertIn("d: unbounded (indirect call)", report)
