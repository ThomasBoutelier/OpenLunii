# SPDX-License-Identifier: GPL-3.0-only
"""Tests de lunii_fw_v2.py.

Images synthétiques uniquement dans Git. Si les images officielles extraites
localement (hors Git) sont présentes, des tests supplémentaires les vérifient :
  OL_LUNII_V2_IMAGES=chemin1:chemin2  (ou détection automatique sous
  references/_ghidra/out/v2/, voir docs/reverse-engineering/ghidra-headless.md).
"""
import importlib.util
import os
import random
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

_spec = importlib.util.spec_from_file_location("lunii_fw_v2", Path(__file__).with_name("lunii_fw_v2.py"))
fw = importlib.util.module_from_spec(_spec)
sys.modules["lunii_fw_v2"] = fw
_spec.loader.exec_module(fw)

ROOT = Path(__file__).resolve().parents[2]


def fake_firmware(size=0x1800) -> bytearray:
    img = bytearray(random.Random(size).randbytes(size))
    struct.pack_into("<II", img, 0, 0x20040000, fw.QSPI_BASE + 0x201)  # SP, Reset|Thumb
    return img


def fake_fa_bin(size=0x2000) -> bytes:
    img = fake_firmware(size)
    struct.pack_into("<I", img, fw.CRC_PTR_OFFSET, fw.QSPI_BASE + size)
    return bytes(img + struct.pack("<I", zlib.crc32(bytes(img))))


def official_images() -> list[Path]:
    env = os.environ.get("OL_LUNII_V2_IMAGES")
    if env:
        return [Path(p) for p in env.split(":") if p]
    base = ROOT / "references/_ghidra/out/v2"
    found = []
    main_parts = [base / "dump_flash.bin/block_90000000.bin", base / "dump_flash.bin/block_90000400.bin"]
    if all(p.exists() for p in main_parts):
        tmp = Path(tempfile.gettempdir()) / "ol_v2_main_test.bin"
        tmp.write_bytes(b"".join(p.read_bytes() for p in main_parts))
        found.append(tmp)
    backup = base / "dump_ext_flash-backup.bin/block_90000000.bin"
    if backup.exists():
        found.append(backup)
    return found


class CrcModelTests(unittest.TestCase):
    def test_stm32_default_reference_vector(self):
        # Valeur de référence du périphérique CRC STM32 (AN4187) : mot 0x12345678 -> 0xDF8A8A2B
        self.assertEqual(fw.crc_stm32_default(struct.pack("<I", 0x12345678)), 0xDF8A8A2B)

    def test_mpeg2_check_value(self):
        self.assertEqual(fw._crc32_mpeg2_bytes(b"123456789"), 0x0376E6E7)

    def test_bootloader_configuration_equals_zlib(self):
        # REV_IN mot + REV_OUT + ~ : doit être le CRC-32 standard
        rnd = random.Random(42)
        for n in (0, 4, 8, 64, 1028):
            data = rnd.randbytes(n)
            with self.subTest(n=n):
                self.assertEqual(fw.crc_lunii_v2_bootloader(data), zlib.crc32(data))
        self.assertEqual(fw.crc_lunii_v2_bootloader(b"12345678"), zlib.crc32(b"12345678"))

    def test_other_configurations_differ(self):
        data = b"OpenLunii" * 4 + b"abcd"
        z = zlib.crc32(data)
        for rin, rout in ((False, False), (True, False), (False, True)):
            v = ~fw.crc_stm32_peripheral(data, rin, rout) & 0xFFFFFFFF
            self.assertNotEqual(v, z)


class VerifyTests(unittest.TestCase):
    def test_valid_fa_bin_accepted(self):
        v = fw.verify(fake_fa_bin())
        self.assertTrue(v.ok, v.reasons)
        self.assertEqual(v.kind, "fa.bin")

    def test_upper_byte_of_pointer_ignored(self):
        img = bytearray(fake_fa_bin())
        ptr = struct.unpack_from("<I", img, 0x400)[0]
        struct.pack_into("<I", img, 0x400, ptr & 0xFFFFFF)
        # Le mot fait partie de la zone couverte : recalculer le CRC
        img[-4:] = struct.pack("<I", zlib.crc32(bytes(img[:-4])))
        self.assertTrue(fw.verify(bytes(img)).ok)

    def test_qspi_image_with_padding_accepted(self):
        self.assertTrue(fw.verify(fake_fa_bin() + b"\xff" * 0x3000).ok)

    def test_corrupted_byte_rejected(self):
        img = bytearray(fake_fa_bin())
        img[0x800] ^= 1
        v = fw.verify(bytes(img))
        self.assertFalse(v.ok)
        self.assertIn("CRC", v.reasons[0])

    def test_truncated_fa_bin_rejected(self):
        self.assertFalse(fw.verify(fake_fa_bin()[:-2]).ok)

    def test_pointer_bounds(self):
        for ptr in (0x0FFC, 0x40000, 0x2002):
            img = bytearray(fake_firmware(0x1800))
            struct.pack_into("<I", img, 0x400, fw.QSPI_BASE + ptr)
            with self.subTest(ptr=hex(ptr)):
                self.assertFalse(fw.verify(bytes(img)).ok)

    def test_tiny_file_rejected(self):
        self.assertFalse(fw.verify(b"\0" * 100).ok)


class PrepareTests(unittest.TestCase):
    def refs(self):
        return [fake_fa_bin(0x2000), fake_fa_bin(0x3000)]

    def test_locked_by_default(self):
        with self.assertRaises(SystemExit) as cm:
            fw.prepare(bytes(fake_firmware()), self.refs(), unlocked=False)
        self.assertIn("VERROU", str(cm.exception))

    def test_requires_two_valid_references(self):
        with self.assertRaises(SystemExit):
            fw.prepare(bytes(fake_firmware()), self.refs()[:1], unlocked=True)
        bad = bytearray(self.refs()[0])
        bad[0x900] ^= 1
        with self.assertRaises(SystemExit):
            fw.prepare(bytes(fake_firmware()), [bytes(bad), self.refs()[1]], unlocked=True)

    def test_bad_vector_table_refused(self):
        img = fake_firmware()
        struct.pack_into("<I", img, 4, 0x08000201)
        with self.assertRaises(SystemExit):
            fw.prepare(bytes(img), self.refs(), unlocked=True)

    def test_oversized_refused(self):
        with self.assertRaises(SystemExit):
            fw.prepare(bytes(fake_firmware(0x40000)), self.refs(), unlocked=True)

    def test_built_image_passes_model(self):
        out = fw.prepare(bytes(fake_firmware(0x1235)), self.refs(), unlocked=True)
        v = fw.verify(out)
        self.assertTrue(v.ok and v.kind == "fa.bin", v.reasons)

    def test_cli_refuses_fa_bin_name(self):
        with tempfile.TemporaryDirectory() as d:
            src = Path(d, "fw.bin")
            src.write_bytes(bytes(fake_firmware()))
            with self.assertRaises(SystemExit):
                fw.main(["prepare", str(src), "-o", str(Path(d, "fa.bin"))])


@unittest.skipUnless(official_images(), "images officielles V2 absentes (hors Git)")
class OfficialImagesTests(unittest.TestCase):
    def test_official_images_pass_model_and_are_unique_match(self):
        for p in official_images():
            data = p.read_bytes()
            with self.subTest(image=p.name):
                v = fw.verify(data)
                self.assertTrue(v.ok, v.reasons)
                self.assertEqual([m.algorithm for m in fw.analyze(data)], ["crc32_zlib"])
                self.assertEqual(fw.crc_lunii_v2_bootloader(data[: v.ptr]), v.stored_crc)
                self.assertEqual(fw.check_vector_table(data), [])


if __name__ == "__main__":
    unittest.main()
