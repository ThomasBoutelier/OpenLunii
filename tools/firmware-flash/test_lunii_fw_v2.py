"""Tests de lunii_fw_v2.py sur des images synthétiques (aucune image Lunii)."""
import importlib.util
import struct
import sys
import unittest
from pathlib import Path

_spec = importlib.util.spec_from_file_location("lunii_fw_v2", Path(__file__).with_name("lunii_fw_v2.py"))
fw = importlib.util.module_from_spec(_spec)
sys.modules["lunii_fw_v2"] = fw
_spec.loader.exec_module(fw)


def fake_firmware(size=0x1000) -> bytearray:
    img = bytearray(b"\xa5" * size)
    struct.pack_into("<II", img, 0, 0x20040000, fw.QSPI_BASE + 0x201)  # SP, Reset|Thumb
    return img


def fake_official(algorithm: str, layout: str, absolute: bool = True) -> bytes:
    img = fake_firmware(0x2000)
    crc_pos = len(img)
    ptr = crc_pos if layout == "ptr=crc" else crc_pos + 4
    struct.pack_into("<I", img, fw.CRC_PTR_OFFSET, (fw.QSPI_BASE if absolute else 0) + ptr)
    crc = fw.ALGORITHMS[algorithm](bytes(img[:crc_pos]))
    return bytes(img + struct.pack("<I", crc))


class CrcTests(unittest.TestCase):
    def test_stm32_hw_reference_vector(self):
        # Valeur de référence du périphérique CRC STM32 (AN4187) : mot 0x12345678 -> 0xDF8A8A2B
        self.assertEqual(fw.crc_stm32_hw(struct.pack("<I", 0x12345678)), 0xDF8A8A2B)

    def test_mpeg2_check_value(self):
        self.assertEqual(fw._crc32_mpeg2_bytes(b"123456789"), 0x0376E6E7)


class AnalyzeTests(unittest.TestCase):
    def test_each_algorithm_and_layout_is_identified_uniquely(self):
        for algo in fw.ALGORITHMS:
            for layout in ("ptr=crc", "ptr=fin, crc avant"):
                for absolute in (True, False):
                    with self.subTest(algo=algo, layout=layout, absolute=absolute):
                        matches = fw.analyze(fake_official(algo, layout, absolute))
                        self.assertEqual(len(matches), 1)
                        self.assertEqual((matches[0].algorithm, matches[0].layout), (algo, layout))

    def test_unknown_algorithm_gives_no_match(self):
        img = bytearray(fake_official("stm32_hw", "ptr=crc"))
        img[-1] ^= 0xFF
        self.assertEqual(fw.analyze(bytes(img)), [])


class PackTests(unittest.TestCase):
    def test_pack_refuses_without_valid_reference(self):
        bad = bytearray(fake_official("stm32_hw", "ptr=crc"))
        bad[-1] ^= 1
        with self.assertRaises(SystemExit):
            fw.pack(bytes(fake_firmware()), bytes(bad))

    def test_pack_refuses_bad_vector_table(self):
        img = fake_firmware()
        struct.pack_into("<I", img, 4, 0x08000201)  # Reset hors QSPI
        with self.assertRaises(SystemExit):
            fw.pack(bytes(img), fake_official("stm32_hw", "ptr=crc"))

    def test_pack_refuses_oversized(self):
        with self.assertRaises(SystemExit):
            fw.pack(bytes(fake_firmware(fw.MAX_MAIN_FW_SIZE)), fake_official("stm32_hw", "ptr=crc"))

    def test_pack_follows_reference_convention(self):
        for algo in fw.ALGORITHMS:
            for layout in ("ptr=crc", "ptr=fin, crc avant"):
                for absolute in (True, False):
                    with self.subTest(algo=algo, layout=layout, absolute=absolute):
                        ref = fake_official(algo, layout, absolute)
                        out = fw.pack(bytes(fake_firmware(0x1234)), ref)
                        m = fw.analyze(out)
                        self.assertEqual([(x.algorithm, x.layout) for x in m], [(algo, layout)])
                        ptr = struct.unpack_from("<I", out, fw.CRC_PTR_OFFSET)[0]
                        self.assertEqual(ptr >= fw.QSPI_BASE, absolute)


if __name__ == "__main__":
    unittest.main()
