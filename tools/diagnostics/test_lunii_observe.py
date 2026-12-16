# SPDX-License-Identifier: GPL-3.0-only
"""Tests of the read-only observation tool: no write to the device, no secret read."""
import importlib.util
import json
import os
import stat
import subprocess
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("lunii_observe", HERE / "lunii_observe.py")
obs = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(obs)

FAKE_SNU = "23023099999999"          # fixture only, never a real device
FAKE_KEY = bytes(range(0x40, 0x60))  # stands for key material at 0x40


def v3_md() -> bytes:
    body = bytearray(0x100)
    body[0:7] = b"\x07\x00" + b"3\x001\x002"
    body[0x1A:0x1A + 14] = FAKE_SNU.encode()
    body[0x40:0x60] = FAKE_KEY
    return bytes(body)


def make_storage(root: Path, md: bytes) -> None:
    (root / ".md").write_bytes(md)
    (root / ".pi").write_bytes(b"\x01" * 16)
    (root / ".content" / "0A1B2C3D").mkdir(parents=True)
    (root / ".content" / "0A1B2C3D" / "ni").write_bytes(b"\x00" * 512)


def tree_state(root: Path) -> dict:
    state = {}
    for dirpath, _, names in os.walk(root):
        for n in names:
            p = Path(dirpath) / n
            st = p.stat()
            state[str(p)] = (p.read_bytes(), st.st_mtime_ns, st.st_mode)
    return state


class StorageTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name) / "LUNII"
        self.root.mkdir()
        make_storage(self.root, v3_md())

    def tearDown(self):
        for dirpath, dirs, files in os.walk(self.tmp.name):
            for n in dirs + files:
                os.chmod(Path(dirpath) / n, stat.S_IRWXU)
        self.tmp.cleanup()

    def test_v3_header_decoded_from_first_bytes_only(self):
        info = obs.md_header(self.root / ".md")
        self.assertEqual(info["model"], "V3 (md version 7)")
        self.assertEqual(info["firmware"], "3.1.2")
        self.assertEqual(info["md_bytes_read"], obs.MD_HEADER_BYTES)
        self.assertLess(obs.MD_HEADER_BYTES, 0x1A)  # never reaches the serial number

    def test_v1_v2_header(self):
        (self.root / ".md").write_bytes(b"\x03\x00" + b"\x00" * 30)
        self.assertEqual(obs.md_header(self.root / ".md")["model"], "V1/V2 (md version 3)")

    def test_inventory_never_exposes_serial_or_keys(self):
        for argv in (["storage", str(self.root), "--allow-writable"],
                     ["storage", str(self.root), "--json", "--allow-writable"]):
            out = subprocess.run([sys.executable, "-I", str(HERE / "lunii_observe.py"), *argv],
                                 capture_output=True, text=True, check=True).stdout
            self.assertNotIn(FAKE_SNU, out)
            self.assertNotIn(FAKE_KEY.hex(), out)
            self.assertIn("3.1.2", out)

    def test_inventory_does_not_modify_the_device(self):
        before = tree_state(self.root)
        out = Path(self.tmp.name) / "snap.json"
        obs.main(["snapshot", str(self.root), "-o", str(out), "--allow-writable"])
        obs.main(["storage", str(self.root), "--allow-writable"])
        self.assertEqual(tree_state(self.root), before)
        self.assertTrue(out.exists())
        self.assertFalse(any(p.name == "snap.json" for p in self.root.rglob("*")))

    def test_works_on_a_read_only_tree(self):
        for dirpath, dirs, files in os.walk(self.root, topdown=False):
            for n in files:
                os.chmod(Path(dirpath) / n, stat.S_IRUSR)
            os.chmod(dirpath, stat.S_IRUSR | stat.S_IXUSR)
        inv = obs.inventory(self.root, allow_writable=True)
        self.assertEqual(len(inv["files"]), 3)
        self.assertEqual(inv["md"]["firmware"], "3.1.2")

    def test_writable_volume_refused_by_default(self):
        with self.assertRaises(SystemExit):
            obs.inventory(self.root)

    def test_snapshot_never_written_on_the_device(self):
        alias = Path(self.tmp.name) / "alias"
        alias.symlink_to(self.root)
        md_before = (self.root / ".md").read_bytes()
        for target in (self.root / ".md", self.root / "snap.json", alias / "snap.json",
                       self.root / ".content" / "x.json"):
            with self.subTest(target=target), self.assertRaises(SystemExit):
                obs.main(["snapshot", str(self.root), "-o", str(target), "--allow-writable"])
        self.assertEqual((self.root / ".md").read_bytes(), md_before)
        self.assertFalse((self.root / "snap.json").exists())

    def test_md_read_requests_exactly_the_header(self):
        sizes = []
        real_read = os.read

        def spy(fd, n):
            sizes.append(n)
            return real_read(fd, n)

        with unittest.mock.patch.object(obs.os, "read", spy):
            obs.md_header(self.root / ".md")
        self.assertEqual(sizes, [obs.MD_HEADER_BYTES])

    def test_md_symlink_refused(self):
        real = Path(self.tmp.name) / "real.md"
        real.write_bytes(v3_md())
        (self.root / ".md").unlink()
        (self.root / ".md").symlink_to(real)
        inv = obs.inventory(self.root, allow_writable=True)
        self.assertNotIn("firmware", inv["md"])
        self.assertEqual(inv["md"]["md_bytes_read"], 0)
        self.assertTrue(inv["files"][".md"]["symlink"])

    def test_serial_like_and_non_utf8_names_are_safe(self):
        (self.root / f"backup-{FAKE_SNU}.bin").write_bytes(b"")
        inv = obs.inventory(self.root, allow_writable=True)
        text = json.dumps(inv) + obs.report_storage(inv)
        self.assertNotIn(FAKE_SNU, text)
        # Non-UTF-8 names (possible on FAT, refused by APFS) arrive as surrogates.
        name = os.fsdecode(b"bad\xffname")
        obs.sanitize(name).encode("utf-8")  # strict UTF-8 output

    def test_limits_mark_inventory_incomplete(self):
        with unittest.mock.patch.object(obs, "MAX_ENTRIES", 1):
            inv = obs.inventory(self.root, allow_writable=True)
        self.assertFalse(inv["complete"])
        self.assertIn("INCOMPLETE", obs.report_storage(inv))

    def test_diff_reports_update_file(self):
        a = obs.inventory(self.root, allow_writable=True)
        b = json.loads(json.dumps(a))
        b["files"]["fa.bin"] = {"size": 614464, "mtime": 1}
        b["files"][".pi"]["size"] = 32
        del b["files"][".content/0A1B2C3D/ni"]
        d = obs.diff(a, b)
        self.assertEqual(d["added"], ["fa.bin"])
        self.assertEqual(d["changed"], [".pi"])
        self.assertEqual(d["removed"], [".content/0A1B2C3D/ni"])
        self.assertIn("fa.bin present", obs.report_storage(b))


class UsbTests(unittest.TestCase):
    def test_macos_parser_flags_lunii_and_redacts_serial(self):
        data = {"SPUSBHostDataType": [{"_name": "USB 3.1 Bus", "_items": [
            {"_name": "Lunii", "USBDeviceKeyVendorID": "0x0483", "USBDeviceKeyProductID": "0xa341",
             "USBDeviceKeyVendorName": "STMicroelectronics", "USBDeviceKeySerialNumber": FAKE_SNU},
            {"_name": "Keyboard", "vendor_id": "0x05ac  (Apple Inc.)", "product_id": "0x0250",
             "serial_num": "ABC"}]}]}
        devices = obs.annotate(obs.parse_macos_usb(data))
        self.assertEqual(len(devices), 2)
        lunii = next(d for d in devices if d["pid"] == 0xA341)
        self.assertTrue(lunii["lunii"])
        self.assertEqual(lunii["serial"], obs.REDACTED)
        self.assertNotIn(FAKE_SNU, json.dumps(devices))
        self.assertNotIn("ABC", json.dumps(devices))

    def test_linux_sysfs_parser(self):
        with tempfile.TemporaryDirectory() as d:
            dev = Path(d) / "1-1"
            dev.mkdir()
            for name, value in {"idVendor": "0483", "idProduct": "a341", "product": "Lunii",
                                "manufacturer": "STM", "serial": FAKE_SNU}.items():
                (dev / name).write_text(value + "\n")
            os.chmod(dev / "serial", 0)  # reading it would fail: it must never be read
            broken = Path(d) / "1-2"
            broken.mkdir()
            (broken / "idVendor").write_text("")
            (broken / "idProduct").write_text("zz")
            intf = Path(d) / "1-1:1.0"
            intf.mkdir()
            dev.joinpath("1-1:1.0").symlink_to(intf)
            for name, value in {"bInterfaceClass": "08", "bInterfaceSubClass": "06",
                                "bInterfaceProtocol": "50"}.items():
                (intf / name).write_text(value)
            devices = obs.annotate(obs.parse_linux_sysfs(Path(d)))
            lunii = next(x for x in devices if x["vid"] == 0x0483)
            self.assertEqual(lunii["interfaces"], [{"class": "08", "subclass": "06", "protocol": "50"}])
            self.assertEqual(lunii["serial"], obs.REDACTED)
            self.assertTrue(lunii["lunii"])
            self.assertEqual(len(devices), 1)  # malformed device skipped, no crash
            os.chmod(dev / "serial", stat.S_IRUSR | stat.S_IWUSR)


class SourceGuardTests(unittest.TestCase):
    def test_no_write_or_device_command_in_source(self):
        src = (HERE / "lunii_observe.py").read_text()
        for forbidden in ('"wb"', '"ab"', '"r+b"', "os.remove", "unlink(", "shutil", "dd ",
                          "diskutil erase", "write_bytes", "chmod"):
            self.assertNotIn(forbidden, src, forbidden)
        # The only write is the snapshot JSON, outside the device by default.
        self.assertEqual(src.count("write_text("), 1)


if __name__ == "__main__":
    unittest.main()
