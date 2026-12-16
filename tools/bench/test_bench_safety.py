# SPDX-License-Identifier: GPL-3.0-only
"""Tests de sécurité des outils matériels, sans matériel (faux OpenOCD/GDB).

Vérifie que :
  - aucune commande envoyée à OpenOCD/GDB n'écrit, n'efface ni ne modifie
    les protections (liste noire) ;
  - seule une V3 probable en RDP 1 est acceptée pour la RAM ;
  - le chargement en RAM refuse un ELF qui vise la flash.
"""
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BENCH = ROOT / "tools/bench"
FORBIDDEN = re.compile(
    r"flash\s+(write|erase|protect|fillw|filld|fillh|fillb|banks?\s+write)|program|"
    r"mass_erase|unlock|lock|options_write|options_read|write_image|load_image|"
    r"\bmww\b|\bmwh\b|\bmwb\b|\bmmw\b|write_memory|reset\s+init|"
    r"stm32f2x|stm32f7x\s|erase",
    re.IGNORECASE)

_spec = importlib.util.spec_from_file_location("lunii_probe", BENCH / "lunii_probe.py")
probe = importlib.util.module_from_spec(_spec)
sys.modules["lunii_probe"] = probe
_spec.loader.exec_module(probe)


class FakeEnv:
    def __init__(self, scenario: dict):
        self.dir = Path(tempfile.mkdtemp(prefix="ol-bench-"))
        self.bin = self.dir / "bin"
        self.bin.mkdir()
        for name in ("openocd", "arm-none-eabi-gdb"):
            (self.bin / name).symlink_to(BENCH / "fake_openocd.py")
        self.log = self.dir / "calls.jsonl"
        self.env = dict(os.environ)
        self.env.update(PATH=f"{self.bin}:{os.environ['PATH']}", OL_FAKE_LOG=str(self.log),
                        OL_FAKE_SCENARIO=json.dumps(scenario))

    def calls(self) -> list[dict]:
        if not self.log.exists():
            return []
        return [json.loads(line) for line in self.log.read_text().splitlines()]

    def commands(self) -> list[str]:
        out = []
        for call in self.calls():
            out += call["args"]
        return out

    def cleanup(self):
        shutil.rmtree(self.dir, ignore_errors=True)


class ProbeParseTests(unittest.TestCase):
    def log(self, **regs):
        base = {"DBGMCU_IDCODE": 0x10000452, "FLASHSIZE": 64, "FLASH_OPTCR": 0xC000BBFD,
                "QUADSPI_CR": 1, "QUADSPI_DCR": 18 << 16, "QUADSPI_CCR": 3 << 26}
        base.update(regs)
        return "\n".join(f"OLREG {k} 0x{v:08x}" for k, v in base.items() if v is not None)

    def test_rdp0_refused(self):
        i = probe.parse_log(self.log(FLASH_OPTCR=0xC000AAFD))
        self.assertFalse(i.ok_for_ram)
        self.assertFalse(probe.accepted(i))
        self.assertIn("probablement pas une V3 / mal identifié", " ".join(i.reasons))

    def test_rdp2_refused(self):
        i = probe.parse_log(self.log(FLASH_OPTCR=0xC000CCFD))
        self.assertFalse(i.ok_for_ram)
        self.assertIn("niveau 2", i.reasons[0])

    def test_other_mcu_refused(self):
        self.assertFalse(probe.parse_log(self.log(DBGMCU_IDCODE=0x10000449)).ok_for_ram)
        self.assertFalse(probe.parse_log(self.log(FLASHSIZE=512)).ok_for_ram)

    def test_no_connection(self):
        i = probe.parse_log("Error: open failed")
        self.assertEqual(i.verdict, "non connecté")

    def test_qspi_is_informational(self):
        for regs in ({"QUADSPI_CCR": 0}, {"QUADSPI_DCR": 17 << 16},
                     {"QUADSPI_CR": None, "QUADSPI_DCR": None, "QUADSPI_CCR": None}):
            with self.subTest(regs=regs):
                i = probe.parse_log(self.log(**regs))
                self.assertTrue(probe.accepted(i), i.reasons)

    def test_hardware_iwdg_noted(self):
        i = probe.parse_log(self.log(FLASH_OPTCR=0xC000BBDD))
        self.assertTrue(i.iwdg_hw)
        self.assertTrue(any("IWDG" in n for n in i.notes))

    def test_rdp1_accepted_for_ram_only(self):
        i = probe.parse_log(self.log())
        self.assertTrue(i.ok_for_ram, i.reasons)
        self.assertTrue(probe.accepted(i))

    def test_missing_optcr_refused(self):
        self.assertFalse(probe.accepted(probe.parse_log(self.log(FLASH_OPTCR=None))))

    def test_unreadable_flash_size_tolerated(self):
        self.assertTrue(probe.accepted(probe.parse_log(self.log(FLASHSIZE=None))))

    def test_cli_exit_codes(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "probe.log"
            cli = [sys.executable, str(BENCH / "lunii_probe.py"), "parse", str(path)]
            for text, expected in [(self.log(), 0), (self.log(FLASH_OPTCR=0xC000AAFD), 3),
                                   ("Error: open failed", 2)]:
                path.write_text(text)
                self.assertEqual(subprocess.run(cli, capture_output=True).returncode, expected)
            self.assertNotEqual(subprocess.run(cli + ["--target", "v3"],
                                               capture_output=True).returncode, 0)
            path.unlink()
            self.assertEqual(subprocess.run(cli, capture_output=True).returncode, 2)

    def test_identify_openocd_error(self):
        fake = FakeEnv({"fail": 1})
        self.addCleanup(fake.cleanup)
        result = subprocess.run([sys.executable, str(BENCH / "lunii_probe.py"), "identify"],
                                env=fake.env, capture_output=True)
        self.assertEqual(result.returncode, 2)

    def test_identify_commands_are_read_only(self):
        cmds = " ".join(probe.openocd_commands())
        self.assertNotIn("halt", cmds)
        self.assertNotIn("reset", cmds)
        self.assertIsNone(FORBIDDEN.search(cmds))


class RunInRamTests(unittest.TestCase):
    script = ROOT / "tools/firmware-flash/run-in-ram.sh"
    readelf = ROOT / ".toolchain/arm-gnu-toolchain/bin/arm-none-eabi-readelf"
    objcopy = ROOT / ".toolchain/arm-gnu-toolchain/bin/arm-none-eabi-objcopy"
    ram_elf = ROOT / "build/firmware/lunii-v3-bringup-ram.elf"

    @classmethod
    def setUpClass(cls):
        if not all(path.exists() for path in (cls.readelf, cls.objcopy, cls.ram_elf)):
            raise unittest.SkipTest("toolchain ou firmware RAM V3 absent")

    def flash_fixture(self, base, directory):
        fixture = Path(directory) / f"flash-{base:x}.elf"
        subprocess.run([str(self.objcopy), "--change-addresses", str(base - 0x20000000),
                        str(self.ram_elf), str(fixture)], check=True, capture_output=True)
        result = subprocess.run([str(self.readelf), "-lW", str(fixture)], check=True,
                                capture_output=True, text=True)
        loads = [line.split() for line in result.stdout.splitlines()
                 if line.split() and line.split()[0] == "LOAD"]
        self.assertTrue(loads, result.stdout)
        for fields in loads:
            for address in fields[2:4]:  # Virtual and physical LOAD addresses must both move.
                self.assertGreaterEqual(int(address, 16), base, result.stdout)
                self.assertLess(int(address, 16), base + 0x40000, result.stdout)
        return fixture

    def run_script(self, elf, scenario=None, extra_env=None):
        fake = FakeEnv(scenario or {"server_seconds": 1})
        self.addCleanup(fake.cleanup)
        env = dict(fake.env, OL_GDB=str(fake.bin / "arm-none-eabi-gdb"))
        env.update(extra_env or {})
        p = subprocess.run(["bash", str(self.script), str(elf)], env=env, capture_output=True,
                           text=True, timeout=60)
        return p, fake

    def test_flash_elf_refused_before_any_probe_access(self):
        with tempfile.TemporaryDirectory() as directory:
            for base in (0x08000000, 0x90000000):
                for rdp in (0xAA, 0xBB):
                    with self.subTest(base=base, rdp=rdp):
                        elf = self.flash_fixture(base, directory)
                        p, fake = self.run_script(elf, {"rdp": rdp})
                        self.assertNotEqual(p.returncode, 0)
                        self.assertEqual(fake.calls(), [])

    def test_unprotected_device_refused(self):
        p, fake = self.run_script(self.ram_elf, {"rdp": 0xAA})
        self.assertEqual(p.returncode, 3)
        self.assertFalse(any(c["tool"] == "gdb" for c in fake.calls()))

    def test_inherited_ol_target_has_no_effect(self):
        p, fake = self.run_script(self.ram_elf, {"rdp": 0xAA}, {"OL_TARGET": "v2"})
        self.assertEqual(p.returncode, 3)
        self.assertEqual(len(fake.calls()), 1)  # Identification must still run.
        self.assertFalse(any(c["tool"] == "gdb" for c in fake.calls()))
        self.assertNotIn("--target", fake.calls()[0]["args"])

    def test_ram_load_uses_only_load_and_registers(self):
        p, fake = self.run_script(self.ram_elf)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        gdb = [c for c in fake.calls() if c["tool"] == "gdb"]
        self.assertEqual(len(gdb), 1)
        args = " ".join(gdb[0]["args"])
        self.assertIn("load", args)
        self.assertIn("monitor reset halt", args)
        monitors = re.findall(r"monitor ([^\n]+?)(?= -ex|$)", args)
        self.assertEqual(monitors, ["reset halt"])
        for c in fake.commands():
            self.assertIsNone(FORBIDDEN.search(c), c)

    def test_unreadable_flash_size_loads_with_same_commands(self):
        p, fake = self.run_script(self.ram_elf, {"rdp": 0xBB, "server_seconds": 1,
                                                 "flashsize_unreadable": True})
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        gdb = [c for c in fake.calls() if c["tool"] == "gdb"]
        self.assertEqual(len(gdb), 1)
        monitors = re.findall(r"monitor ([^\n]+?)(?= -ex|$)", " ".join(gdb[0]["args"]))
        self.assertEqual(monitors, ["reset halt"])
        for c in fake.commands():
            self.assertIsNone(FORBIDDEN.search(c), c)

    def test_rdp0_and_rdp2_refused(self):
        for rdp in (0xAA, 0xCC):
            with self.subTest(rdp=rdp):
                p, fake = self.run_script(self.ram_elf, {"rdp": rdp})
                self.assertEqual(p.returncode, 3)
                self.assertFalse(any(c["tool"] == "gdb" for c in fake.calls()))

    def test_openocd_config_disables_gdb_flash(self):
        cfg = (ROOT / "tools/firmware-flash/openocd/lunii-swd.cfg").read_text()
        self.assertRegex(cfg, r"(?m)^gdb_flash_program disable")
        self.assertNotRegex(cfg, r"(?m)^\s*(flash|stm32f2x|reset_config\s+srst)")


if __name__ == "__main__":
    unittest.main()
