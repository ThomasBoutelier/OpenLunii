# SPDX-License-Identifier: GPL-3.0-only
"""Tests de sécurité des outils matériels, sans matériel (faux OpenOCD/GDB).

Vérifie que :
  - aucune commande envoyée à OpenOCD/GDB n'écrit, n'efface ni ne modifie
    les protections (liste noire) ;
  - la sauvegarde s'arrête sur un MCU non reconnu ou protégé (RDP ≠ 0) ;
  - une sauvegarde tronquée, incohérente ou sans QSPI est marquée INCOMPLÈTE ;
  - la QSPI n'est lue que si elle est mappée ;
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
        base = {"DBGMCU_IDCODE": 0x10000452, "FLASHSIZE": 64, "FLASH_OPTCR": 0xC000AAFD,
                "QUADSPI_CR": 1, "QUADSPI_DCR": 18 << 16, "QUADSPI_CCR": 3 << 26}
        base.update(regs)
        return "\n".join(f"OLREG {k} 0x{v:08x}" for k, v in base.items() if v is not None)

    def test_v2_accepted(self):
        i = probe.parse_log(self.log())
        self.assertTrue(i.ok_for_v2_backup, i.reasons)
        self.assertEqual(probe.qspi_dump_size(i), 0x80000)

    def test_rdp1_refused(self):
        self.assertFalse(probe.parse_log(self.log(FLASH_OPTCR=0xC000BBFD)).ok_for_v2_backup)

    def test_rdp2_refused(self):
        i = probe.parse_log(self.log(FLASH_OPTCR=0xC000CCFD))
        self.assertFalse(i.ok_for_v2_backup)
        self.assertIn("niveau 2", i.reasons[0])

    def test_other_mcu_refused(self):
        self.assertFalse(probe.parse_log(self.log(DBGMCU_IDCODE=0x10000449)).ok_for_v2_backup)
        self.assertFalse(probe.parse_log(self.log(FLASHSIZE=512)).ok_for_v2_backup)

    def test_no_connection(self):
        i = probe.parse_log("Error: open failed")
        self.assertEqual(i.verdict, "non connecté")

    def test_qspi_not_mapped_or_small(self):
        i = probe.parse_log(self.log(QUADSPI_CCR=0))
        self.assertEqual(probe.qspi_dump_size(i), 0)
        i = probe.parse_log(self.log(QUADSPI_DCR=17 << 16))
        self.assertEqual(probe.qspi_dump_size(i), 0x40000)

    def test_hardware_iwdg_noted(self):
        i = probe.parse_log(self.log(FLASH_OPTCR=0xC000AADD))
        self.assertTrue(i.iwdg_hw)
        self.assertTrue(any("IWDG" in n for n in i.notes))

    # --- Explicit V3 target (ADR 0013): RAM execution only, never backup ---
    def test_v3_target_accepts_rdp1_for_ram_only(self):
        i = probe.parse_log(self.log(FLASH_OPTCR=0xC000BBFD), target="v3")
        self.assertTrue(i.ok_for_v3_ram, i.reasons)
        self.assertFalse(i.ok_for_v2_backup)
        self.assertTrue(probe.accepted(i))

    def test_v3_target_refuses_rdp0_rdp2_and_other_mcu(self):
        for regs in ({"FLASH_OPTCR": 0xC000AAFD}, {"FLASH_OPTCR": 0xC000CCFD},
                     {"FLASH_OPTCR": 0xC000BBFD, "DBGMCU_IDCODE": 0x10000449},
                     {"FLASH_OPTCR": None}):
            with self.subTest(regs=regs):
                i = probe.parse_log(self.log(**regs), target="v3")
                self.assertFalse(i.ok_for_v3_ram)
                self.assertFalse(i.ok_for_v2_backup)
                self.assertFalse(probe.accepted(i))

    def test_v3_tolerates_unreadable_flash_size_but_v2_does_not(self):
        text = self.log(FLASH_OPTCR=0xC000BBFD, FLASHSIZE=None)
        self.assertTrue(probe.parse_log(text, target="v3").ok_for_v3_ram)
        self.assertFalse(probe.parse_log(self.log(FLASHSIZE=None)).ok_for_v2_backup)

    def test_default_target_never_grants_v3_ram(self):
        i = probe.parse_log(self.log(FLASH_OPTCR=0xC000BBFD))
        self.assertEqual(i.target, "v2")
        self.assertFalse(i.ok_for_v3_ram)
        self.assertFalse(probe.accepted(i))

    def test_cli_exit_codes_follow_target(self):
        with tempfile.NamedTemporaryFile("w", suffix=".log", delete=False) as f:
            f.write(self.log(FLASH_OPTCR=0xC000BBFD))
        self.addCleanup(os.unlink, f.name)
        cli = [sys.executable, str(BENCH / "lunii_probe.py"), "parse", f.name]
        self.assertEqual(subprocess.run(cli, capture_output=True).returncode, 3)
        self.assertEqual(subprocess.run(cli + ["--target", "v3"], capture_output=True).returncode, 0)
        self.assertNotEqual(subprocess.run(cli + ["--target", "v4"], capture_output=True).returncode, 0)

    def test_identify_commands_are_read_only(self):
        cmds = " ".join(probe.openocd_commands())
        self.assertNotIn("halt", cmds)
        self.assertNotIn("reset", cmds)
        self.assertIsNone(FORBIDDEN.search(cmds))


class BackupScriptTests(unittest.TestCase):
    script = ROOT / "tools/firmware-backup/lunii_v2_backup.sh"

    def run_backup(self, scenario: dict, extra_env: dict | None = None):
        fake = FakeEnv(scenario)
        fake.env.update(extra_env or {})
        self.addCleanup(fake.cleanup)
        name = f"test-{os.getpid()}-{len(fake.dir.name)}"
        # Run the real backup script in a disposable tree, away from device data.
        script = fake.dir / "tools/firmware-backup" / self.script.name
        script.parent.mkdir(parents=True)
        shutil.copyfile(self.script, script)
        for folder in ("bench", "firmware-flash"):
            (fake.dir / "tools" / folder).symlink_to(ROOT / "tools" / folder)
        (script.parent / "backup_manifest.py").symlink_to(self.script.parent / "backup_manifest.py")
        p = subprocess.run(["bash", str(script), name], env=fake.env, capture_output=True,
                           text=True, timeout=120)
        out_root = fake.dir / "backups" / name
        self.addCleanup(shutil.rmtree, out_root, True)
        dirs = sorted(out_root.glob("*")) if out_root.exists() else []
        return p, fake, (dirs[-1] if dirs else None)

    def assert_no_forbidden(self, fake):
        for c in fake.commands():
            self.assertIsNone(FORBIDDEN.search(c), f"commande interdite : {c}")
            self.assertNotRegex(c, r"^reset", f"reset interdit pendant la sauvegarde : {c}")

    def test_complete_backup(self):
        p, fake, out = self.run_backup({})
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertFalse((out / "INCOMPLETE").exists())
        man = json.loads((out / "manifest.json").read_text())
        self.assertTrue(man["complete"])
        self.assertEqual(man["controles"]["qspi_principal"]["crc_bootloader"], "valide")
        self.assert_no_forbidden(fake)
        self.assertEqual(subprocess.run([sys.executable, str(ROOT / "tools/firmware-backup/backup_manifest.py"),
                                         "--check", str(out)], capture_output=True).returncode, 0)
        (out / "otp.bin").write_bytes(b"x")
        self.assertNotEqual(subprocess.run([sys.executable, str(ROOT / "tools/firmware-backup/backup_manifest.py"),
                                            "--check", str(out)], capture_output=True).returncode, 0)

    def test_rdp1_stops_before_any_dump(self):
        p, fake, out = self.run_backup({"rdp": 0xBB})
        self.assertEqual(p.returncode, 3)
        self.assertEqual(list(out.glob("*.bin*")), [])
        self.assertEqual(len(fake.calls()), 1)  # identification seulement
        self.assert_no_forbidden(fake)

    def test_v3_target_never_enables_backup(self):
        # The backup tool has no V3 mode: an inherited OL_TARGET must not change that.
        p, fake, out = self.run_backup({"rdp": 0xBB}, {"OL_TARGET": "v3"})
        self.assertEqual(p.returncode, 3)
        self.assertEqual(list(out.glob("*.bin*")), [])
        self.assertEqual(len(fake.calls()), 1)
        self.assert_no_forbidden(fake)

    def test_unknown_mcu_stops(self):
        p, fake, out = self.run_backup({"dev_id": 0x449})
        self.assertEqual(p.returncode, 3)
        self.assertEqual(len(fake.calls()), 1)

    def test_qspi_unmapped_after_identification(self):
        # QSPI non mappée : non bloquante pour l'identification, lecture sautée
        # par la condition OpenOCD, sauvegarde marquée incomplète.
        fake_sc = {"qspi_mapped": False}
        p, fake, out = self.run_backup(fake_sc)
        self.assertEqual(p.returncode, 1)
        self.assertFalse(list(out.glob("qspi.bin*")))
        self.assertTrue((out / "INCOMPLETE").exists())

    def test_truncated_dump_is_incomplete(self):
        p, fake, out = self.run_backup({"truncate": "internal_flash"})
        self.assertEqual(p.returncode, 1)
        self.assertTrue((out / "INCOMPLETE").exists())

    def test_pass_mismatch_is_incomplete(self):
        p, fake, out = self.run_backup({"differ": "otp"})
        self.assertEqual(p.returncode, 1)
        self.assertTrue((out / "otp.bin.1").exists() and (out / "otp.bin.2").exists())

    def test_corrupted_qspi_detected_by_crc(self):
        p, fake, out = self.run_backup({"corrupt_qspi": True})
        self.assertEqual(p.returncode, 1)
        man = json.loads((out / "manifest.json").read_text())
        self.assertIn("INVALIDE", man["controles"]["qspi_principal"]["crc_bootloader"])

    def test_openocd_failure(self):
        p, fake, out = self.run_backup({"fail": 1})
        self.assertNotEqual(p.returncode, 0)
        self.assertTrue((out / "INCOMPLETE").exists())


class RunInRamTests(unittest.TestCase):
    script = ROOT / "tools/firmware-flash/run-in-ram.sh"
    readelf = ROOT / ".toolchain/arm-gnu-toolchain/bin/arm-none-eabi-readelf"
    ram_elf = ROOT / "build/firmware/lunii-v2-bringup-ram.elf"
    qspi_elf = ROOT / "build/firmware/lunii-v2-bringup-qspi.elf"

    def setUp(self):
        if not (self.readelf.exists() and self.ram_elf.exists() and self.qspi_elf.exists()):
            self.skipTest("toolchain ou firmwares absents (make firmware)")

    def run_script(self, elf, scenario=None, target=None):
        fake = FakeEnv(scenario or {"server_seconds": 1})
        self.addCleanup(fake.cleanup)
        env = dict(fake.env, OL_GDB=str(fake.bin / "arm-none-eabi-gdb"))
        if target is not None:
            env["OL_TARGET"] = target
        p = subprocess.run(["bash", str(self.script), str(elf)], env=env, capture_output=True,
                           text=True, timeout=60)
        return p, fake

    def test_flash_elf_refused_before_any_probe_access(self):
        p, fake = self.run_script(self.qspi_elf)
        self.assertNotEqual(p.returncode, 0)
        self.assertEqual(fake.calls(), [])

    def test_protected_device_refused(self):
        p, fake = self.run_script(self.ram_elf, {"rdp": 0xBB})
        self.assertEqual(p.returncode, 3)
        self.assertFalse(any(c["tool"] == "gdb" for c in fake.calls()))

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

    def test_v3_target_loads_protected_device_with_same_commands(self):
        p, fake = self.run_script(self.ram_elf, {"rdp": 0xBB, "server_seconds": 1,
                                                 "flashsize_unreadable": True}, target="v3")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        gdb = [c for c in fake.calls() if c["tool"] == "gdb"]
        self.assertEqual(len(gdb), 1)
        monitors = re.findall(r"monitor ([^\n]+?)(?= -ex|$)", " ".join(gdb[0]["args"]))
        self.assertEqual(monitors, ["reset halt"])
        for c in fake.commands():
            self.assertIsNone(FORBIDDEN.search(c), c)

    def test_v3_target_refuses_unprotected_or_level2_device(self):
        for rdp in (0xAA, 0xCC):
            with self.subTest(rdp=rdp):
                p, fake = self.run_script(self.ram_elf, {"rdp": rdp}, target="v3")
                self.assertEqual(p.returncode, 3)
                self.assertFalse(any(c["tool"] == "gdb" for c in fake.calls()))

    def test_invalid_target_refused_before_probe_access(self):
        p, fake = self.run_script(self.ram_elf, target="v2; flash")
        self.assertEqual(p.returncode, 2)
        self.assertEqual(fake.calls(), [])

    def test_v3_target_still_refuses_flash_elf(self):
        p, fake = self.run_script(self.qspi_elf, {"rdp": 0xBB}, target="v3")
        self.assertNotEqual(p.returncode, 0)
        self.assertEqual(fake.calls(), [])

    def test_openocd_config_disables_gdb_flash(self):
        cfg = (ROOT / "tools/firmware-flash/openocd/lunii-swd.cfg").read_text()
        self.assertRegex(cfg, r"(?m)^gdb_flash_program disable")
        self.assertNotRegex(cfg, r"(?m)^\s*(flash|stm32f2x|reset_config\s+srst)")


if __name__ == "__main__":
    unittest.main()
