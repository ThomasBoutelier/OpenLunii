# SPDX-License-Identifier: GPL-3.0-only
"""Tests of the read-only observation tool: no write to the device, no secret read."""
import importlib.util
import copy
import io
from contextlib import redirect_stdout, redirect_stderr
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
    # Little-endian u32 pair, as observed on a real V3 (EXP 2026-12-16).
    body[0x38:0x40] = (1).to_bytes(4, "little") + (0x10).to_bytes(4, "little")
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
        patcher = unittest.mock.patch.object(obs.platform, "system", return_value="Linux")
        patcher.start()
        self.addCleanup(patcher.stop)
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
        self.assertLessEqual(obs.MD_HEADER_BYTES, 0x1A)  # [0, MD_HEADER_BYTES) never reaches the serial number at 0x1A

    def test_v1_v2_header(self):
        (self.root / ".md").write_bytes(b"\x03\x00" + b"\x00" * 30)
        self.assertEqual(obs.md_header(self.root / ".md")["model"], "V1/V2 (md version 3)")

    def test_inventory_never_exposes_serial_or_keys(self):
        for argv in (["storage", str(self.root), "--allow-writable", "--not-a-lunii"],
                     ["storage", str(self.root), "--json", "--allow-writable", "--not-a-lunii"]):
            out = subprocess.run([sys.executable, "-I", str(HERE / "lunii_observe.py"), *argv],
                                 capture_output=True, text=True, check=True).stdout
            self.assertNotIn(FAKE_SNU, out)
            self.assertNotIn(FAKE_KEY.hex(), out)
            self.assertIn("3.1.2", out)

    def test_inventory_does_not_modify_the_device(self):
        before = tree_state(self.root)
        out = Path(self.tmp.name) / "snap.json"
        obs.main(["snapshot", str(self.root), "-o", str(out), "--allow-writable"])
        obs.main(["storage", str(self.root), "--allow-writable", "--not-a-lunii"])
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
        requests = []
        real_read = os.read
        real_pread = os.pread

        def spy(fd, n):
            sizes.append(n)
            requests.append((os.lseek(fd, 0, os.SEEK_CUR), n))
            return real_read(fd, n)

        def pread_spy(fd, n, offset):
            requests.append((offset, n))
            return real_pread(fd, n, offset)

        with unittest.mock.patch.object(obs.os, "read", spy), \
                unittest.mock.patch.object(obs.os, "pread", pread_spy):
            obs.md_header(self.root / ".md")
        self.assertEqual(sizes, [obs.MD_HEADER_BYTES])
        self.assertEqual(requests, [(0, 0x1A), (0x38, 8)])
        for offset, length in requests:
            self.assertFalse(offset < 0x38 and offset + length > 0x1A)
            self.assertLessEqual(offset + length, 0x40)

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

    def test_update_names_are_root_only_and_never_opened(self):
        names = ("FA.BIN", "fa.bin.tmp", "fa_d.bin", "fad.bin")
        for name in names:
            (self.root / name).write_bytes(b"fixture")
        (self.root / ".content" / "fa.bin").write_bytes(b"fixture")
        with unittest.mock.patch.object(obs.os, "open", wraps=os.open) as op, \
                unittest.mock.patch.object(io, "open", wraps=io.open) as path_op, \
                unittest.mock.patch("builtins.open", wraps=open) as builtin_op:
            inv = obs.inventory(self.root, allow_writable=True)
        for spy in (op, path_op, builtin_op):
            for call in spy.call_args_list:
                self.assertNotIn(Path(call.args[0]).name.lower(), obs.UPDATE_NAMES)
        report = obs.report_storage(inv)
        for name in names:
            self.assertEqual(obs.root_classification(name), "lunii")
            self.assertIn(name + " present", report)
        self.assertNotIn(".content/fa.bin present", report)
        self.assertIn("sensitive", report)
        inv["files"]["fa_d.bin"]["symlink"] = True
        self.assertNotIn("fa_d.bin present", obs.report_storage(inv))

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


def ioreg_fixture(writes=0):
    return [{"IOObjectClass": "IOUSBHostDevice", "idVendor": 1155, "idProduct": 41793,
             "locationID": 0x12300000, "UsbLinkSpeed": 480,
             "USB Serial Number": FAKE_SNU, "kUSBSerialNumberString": FAKE_SNU, "iSerialNumber": 3,
             "IORegistryEntryChildren": [
                 {"IOObjectClass": "IOUSBHostInterface", "bInterfaceClass": 8,
                  "bInterfaceSubClass": 6, "bInterfaceProtocol": 0x50,
                  "IORegistryEntryChildren": [
                      # Real macOS trees: driver nubs repeat the interface fields.
                      {"IOObjectClass": "IOUSBMassStorageInterfaceNub", "bInterfaceClass": 8,
                       "bInterfaceSubClass": 6, "bInterfaceProtocol": 0x50},
                      {"IOObjectClass": "IOUSBMassStorageDriverNub", "bInterfaceClass": 8,
                       "bInterfaceSubClass": 6, "bInterfaceProtocol": 0x50},
                      {"Vendor Identification": "STM", "Product Identification": "Product",
                       "Product Revision Level": "0.01", "IORegistryEntryChildren": [
                           {"IOObjectClass": "IOBlockStorageDriver", "Statistics": {
                               "Bytes (Read)": 4096, "Bytes (Write)": writes,
                               "Operations (Read)": 8, "Operations (Write)": writes // 512},
                            "IORegistryEntryChildren": [
                                {"BSD Name": "disk11", "Whole": True, "Size": 8192,
                                 "Content": "FDisk_partition_scheme", "IORegistryEntryChildren": [
                                     {"BSD Name": "disk11s1", "Whole": False, "Size": 4096,
                                      "Content": "DOS_FAT_32", "USB Serial Number": FAKE_SNU}]}]}]}]}]}]


def descriptor_fixture():
    return [{"bLength": 18, "bDescriptorType": 1, "bcdUSB": 0x0201,
             "bDeviceClass": 0, "bDeviceSubClass": 0, "bDeviceProtocol": 0,
             "bMaxPacketSize0": 64, "idVendor": 0x0483, "idProduct": 0xA341,
             "bcdDevice": 0x0200, "iManufacturer": 1, "iProduct": 2,
             "serial_string": True, "bNumConfigurations": 1, "bus": 1, "address": 2, "speed": 3,
             "configurations": [{"bLength": 9, "bDescriptorType": 2, "wTotalLength": 32,
                "bNumInterfaces": 1, "bConfigurationValue": 1, "iConfiguration": 0,
                "bmAttributes": 0xC0, "MaxPower": 50, "extra_length": 0,
                "interfaces": [{"altsettings": [{"bInterfaceNumber": 0,
                    "bAlternateSetting": 0, "bNumEndpoints": 2, "bInterfaceClass": 8,
                    "bInterfaceSubClass": 6, "bInterfaceProtocol": 0x50, "extra_length": 0,
                    "endpoints": [{"bEndpointAddress": addr, "bmAttributes": 2,
                        "wMaxPacketSize": 512, "bInterval": 0, "extra_length": 0}
                        for addr in (0x81, 0x01)]}]}]}]}]


class IoregRegressionTests(unittest.TestCase):
    def test_interface_counted_once_despite_driver_nubs(self):
        dev = obs.lunii_ioreg(ioreg_fixture())[0]
        self.assertEqual(len(dev["interfaces"]), 1)
        self.assertNotIn(FAKE_SNU, json.dumps(dev))

    def test_names_taken_from_ioreg_without_serial(self):
        data = ioreg_fixture()
        data[0].update({"USB Product Name": "Lunii", "USB Vendor Name": "STMicroelectronics",
                        "USB Address": 2})
        names = obs.ioreg_names(data)
        self.assertEqual(names[(0x0483, 0xA341, 2)], ("Lunii", "STMicroelectronics"))
        self.assertNotIn(FAKE_SNU, json.dumps(list(names.values())))
        with unittest.mock.patch.object(obs.platform, "system", return_value="Darwin"), \
                unittest.mock.patch.object(obs, "cached_usb_descriptors", return_value=descriptor_fixture()), \
                unittest.mock.patch.object(obs, "ioreg_data", return_value=data):
            dev = obs.list_usb()[0]
        self.assertEqual((dev["name"], dev["vendor"]), ("Lunii", "STMicroelectronics"))


class RealDeviceRegressionTests(unittest.TestCase):
    """Cases met on a real V3 on 2026-12-16."""

    def _md(self, version: bytes) -> Path:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        body = bytearray(v3_md())
        body[0:0x1A] = (b"\x06\x00" + version).ljust(0x1A, b"\x00")
        p = Path(tmp.name) / ".md"
        p.write_bytes(bytes(body))
        return p

    def test_version_is_a_string_as_on_the_real_device(self):
        # Raw bytes seen on v3-a: 06 00 33 2e 31 2e 35 00
        self.assertEqual(obs.md_header(self._md(b"3.1.5"))["firmware"], "3.1.5")
        self.assertEqual(obs.md_header(self._md(b"3.1.15"))["firmware"], "3.1.15")
        self.assertEqual(obs.md_header(self._md(b"3.10.15"))["firmware"], "3.10.15")

    def test_host_protected_spotlight_does_not_make_inventory_incomplete(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d) / "LUNII"
            root.mkdir()
            make_storage(root, v3_md())
            spot = root / ".Spotlight-V100"
            (spot / "inner").mkdir(parents=True)
            os.chmod(spot, 0)
            try:
                with unittest.mock.patch.object(obs.platform, "system", return_value="Linux"):
                    inv = obs.inventory(root, allow_writable=True, not_a_lunii=True)
            finally:
                os.chmod(spot, stat.S_IRWXU)
            self.assertTrue(inv["complete"])
            self.assertEqual(inv["errors"], [])
            self.assertEqual(inv["skipped_host_artefacts"][0]["path"], ".Spotlight-V100")

    def test_permission_error_on_device_data_still_marks_incomplete(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d) / "LUNII"
            root.mkdir()
            make_storage(root, v3_md())
            pack = root / ".content" / "0A1B2C3D"
            os.chmod(pack, 0)
            try:
                with unittest.mock.patch.object(obs.platform, "system", return_value="Linux"):
                    inv = obs.inventory(root, allow_writable=True, not_a_lunii=True)
            finally:
                os.chmod(pack, stat.S_IRWXU)
            self.assertFalse(inv["complete"])

    def test_lunii_qt_files_are_classified_as_third_party(self):
        self.assertEqual(obs.root_classification(".pi.hidden"), "third-party tool")
        self.assertEqual(obs.root_classification(".md"), "lunii")
        self.assertEqual(obs.root_classification("._.pi.hidden"), "host artefact")

    def test_read_errors_of_the_device_are_reported(self):
        data = ioreg_fixture()
        driver = data[0]["IORegistryEntryChildren"][0]["IORegistryEntryChildren"][-1]["IORegistryEntryChildren"][0]
        driver["Statistics"]["Errors (Read)"] = 22
        self.assertEqual(obs.lunii_ioreg(data)[0]["statistics"]["Errors (Read)"], 22)


class DescriptorTests(unittest.TestCase):
    def test_cached_descriptor_annotation(self):
        for system in ("Darwin", "Linux"):
            with unittest.mock.patch.object(obs.platform, "system", return_value=system), \
                    unittest.mock.patch.object(obs, "cached_usb_descriptors", return_value=descriptor_fixture()):
                dev = obs.annotate(obs.list_usb())[0]
            self.assertTrue(dev["lunii"])
            self.assertTrue(dev["serial_string"])
            self.assertNotIn("iSerialNumber", dev)
            self.assertEqual(dev["bcdUSB"], 0x0201)
            self.assertEqual(dev["bcdDevice"], 0x0200)
            self.assertEqual(dev["bMaxPacketSize0"], 64)
            cfg = dev["configurations"][0]
            self.assertEqual((cfg["wTotalLength"], cfg["bmAttributes"], cfg["MaxPower"]), (32, 0xC0, 50))
            alt = cfg["interfaces"][0]["altsettings"][0]
            self.assertEqual(alt["class_name"], "Mass storage")
            self.assertEqual([e["address"] for e in alt["endpoints"]], ["0x81", "0x01"])
            self.assertEqual([e["direction"] for e in alt["endpoints"]], ["IN", "OUT"])
            self.assertTrue(all(e["transfer_type"] == "bulk" and e["wMaxPacketSize"] == 512
                                for e in alt["endpoints"]))

    def test_all_altsettings_configurations_and_classes(self):
        data = descriptor_fixture()
        cfg = data[0]["configurations"][0]
        alt = cfg["interfaces"][0]["altsettings"][0]
        cfg["interfaces"][0]["altsettings"] = [dict(alt, bInterfaceClass=c) for c in obs.USB_CLASSES]
        data[0]["configurations"].append(copy.deepcopy(cfg))
        result = obs.format_usb(data)
        self.assertEqual(len(result[0]["configurations"]), 2)
        self.assertEqual([a["class_name"] for a in cfg["interfaces"][0]["altsettings"]],
                         list(obs.USB_CLASSES.values()))

    def test_missing_libusb_is_tool_limitation(self):
        with unittest.mock.patch.object(obs, "cached_usb_descriptors", return_value=None), \
                unittest.mock.patch.object(obs.platform, "system", return_value="Darwin"), \
                redirect_stderr(io.StringIO()) as err:
            self.assertEqual(obs.list_usb(), [])
        self.assertIn("tool limitation: libusb not available, endpoints not listed", err.getvalue())

    def test_usb_cli_missing_library_does_not_diagnose_device(self):
        with unittest.mock.patch.object(obs, "cached_usb_descriptors", return_value=None), \
                unittest.mock.patch.object(obs.platform, "system", return_value="Darwin"), \
                redirect_stdout(io.StringIO()) as output, redirect_stderr(io.StringIO()) as err:
            obs.main(["usb"])
        self.assertIn("tool limitation", err.getvalue())
        self.assertNotIn("no known Lunii", output.getvalue())
        self.assertNotIn("plugged", output.getvalue())

    def test_real_libusb_enumeration_only_if_available(self):
        # Enumeration only: no descriptor access or device handles, no device required.
        if obs.load_libusb() is None:
            self.skipTest("libusb not available")
        self.assertEqual(obs.cached_usb_descriptors(enumerate_only=True), [])


class IoregTests(unittest.TestCase):
    def test_allowlisted_subtree(self):
        data = ioreg_fixture()
        data.append({"idVendor": 1, "idProduct": 2, "USB Serial Number": FAKE_SNU})
        devices = obs.lunii_ioreg(data)
        self.assertEqual(len(devices), 1)
        dev = devices[0]
        self.assertEqual(dev["location_id"], 0x12300000)
        self.assertEqual(dev["speed"], 480)
        self.assertEqual(dev["interfaces"], [{"bInterfaceClass": 8, "bInterfaceSubClass": 6,
                                              "bInterfaceProtocol": 0x50}])
        self.assertEqual(dev["scsi"], {"Vendor Identification": "STM", "Product Identification": "Product",
                                       "Product Revision Level": "0.01"})
        self.assertEqual([m["BSD Name"] for m in dev["media"]], ["disk11", "disk11s1"])
        self.assertEqual(dev["media"][1]["Size"], 4096)
        self.assertEqual(dev["statistics"]["Bytes (Read)"], 4096)
        text = json.dumps(devices)
        for secret in (FAKE_SNU, "USB Serial Number", "kUSBSerialNumberString", "iSerialNumber"):
            self.assertNotIn(secret, text)

    def test_matching_interface_is_not_a_second_device(self):
        data = ioreg_fixture(512)
        interface = data[0]["IORegistryEntryChildren"][0]
        interface.update(idVendor=1155, idProduct=41793)
        data[0]["IORegistryEntryChildren"].append({"IOObjectClass": "UnrelatedService",
            "Statistics": {"Bytes (Write)": 9999, "Operations (Write)": 99}})
        devices = obs.lunii_ioreg(data)
        self.assertEqual(len(devices), 1)
        self.assertEqual(devices[0]["statistics"]["Bytes (Write)"], 512)
        self.assertEqual(devices[0]["statistics"]["Operations (Write)"], 1)

    def test_locate_filters_diskutil(self):
        with unittest.mock.patch.object(obs, "ioreg_data", return_value=ioreg_fixture()), \
                unittest.mock.patch.object(obs, "diskutil_info", return_value={
                    "MountPoint": "/fixture/LUNII", "WritableVolume": False, "ReadOnlyVolume": True,
                    "FilesystemType": "msdos", "VolumeName": "LUNII", "VolumeUUID": "secret"}) as disk, \
                redirect_stdout(io.StringIO()) as output:
            obs.main(["locate"])
        disk.assert_called_once_with("disk11s1")
        result = json.loads(output.getvalue())
        self.assertEqual(result[0]["media"][1]["volume"]["ReadOnlyVolume"], True)
        self.assertNotIn("secret", output.getvalue())
        self.assertNotIn("VolumeUUID", output.getvalue())

    def test_empty_usb_sources_are_inconclusive(self):
        with unittest.mock.patch.object(obs.subprocess, "run", return_value=
                subprocess.CompletedProcess([], 0, b"")):
            with self.assertRaisesRegex(OSError, "presence is unknown"):
                obs.locate()
            with self.assertRaisesRegex(OSError, "volume data"):
                obs.diskutil_info("fixture")
        with unittest.mock.patch.object(obs, "cached_usb_descriptors", return_value=[]), \
                redirect_stdout(io.StringIO()) as out, redirect_stderr(io.StringIO()) as err:
            obs.main(["usb", "--json"])
        self.assertEqual(json.loads(out.getvalue()), [])
        self.assertIn("presence is unknown", err.getvalue())

    def test_plist_command_wrappers(self):
        import plistlib
        with unittest.mock.patch.object(obs.subprocess, "run", return_value=
                subprocess.CompletedProcess([], 0, plistlib.dumps({"ok": True}))) as run:
            self.assertEqual(obs.diskutil_info("fixture"), {"ok": True})
            self.assertEqual(obs.ioreg_data(), {"ok": True})
        self.assertEqual(run.call_args_list[0].args[0], ["diskutil", "info", "-plist", "fixture"])
        self.assertEqual(run.call_args_list[1].args[0], ["ioreg", "-a", "-r", "-c", "IOUSBHostDevice", "-l"])


class ExtendedStorageTests(unittest.TestCase):
    setUp = StorageTests.setUp
    tearDown = StorageTests.tearDown

    def test_hardware_header(self):
        md = obs.md_header(self.root / ".md")
        self.assertEqual(md["hardware"], "1.10")
        self.assertEqual(md["hardware_raw"], "0100000010000000")
        self.assertEqual(md["hardware_status"], "HYP")

    def test_hardware_hex_survives_saved_string_redaction(self):
        inv = obs.inventory(self.root, True)
        self.assertEqual(bytes.fromhex(inv["md"]["hardware_raw"]), v3_md()[0x38:0x40])
        self.assertIn("01 00 00 00 10 00 00 00", obs.report_storage(inv))
        self.assertNotIn(FAKE_SNU, json.dumps(inv))

    def test_json_numbers_survive_redaction_and_strings_do_not(self):
        out = Path(self.tmp.name) / "snapshot.json"
        obs.main(["snapshot", str(self.root), "-o", str(out), "--allow-writable"])
        inv = json.loads(out.read_text())
        self.assertGreater(inv["taken_at"], 1_000_000_000)
        self.assertEqual(bytes.fromhex(inv["md"]["hardware_raw"]), v3_md()[0x38:0x40])
        self.assertEqual(obs.safe_value({"number": 123456789012, "text": FAKE_SNU}),
                         {"number": 123456789012, "text": "<redacted>"})

    def test_diff_cli_incomplete_flag_and_redaction(self):
        before, after = Path(self.tmp.name) / "before.json", Path(self.tmp.name) / "after.json"
        before.write_text(json.dumps({"files": {}}))
        after.write_text(json.dumps({"files": {FAKE_SNU: {}}, "complete": True}))
        argv = ["diff", str(before), str(after)]
        with self.assertRaises(SystemExit):
            obs.main(argv)
        with redirect_stdout(io.StringIO()) as output, redirect_stderr(io.StringIO()) as err:
            obs.main(argv + ["--allow-incomplete"])
        self.assertTrue(json.loads(output.getvalue())["incomplete"])
        self.assertNotIn(FAKE_SNU, output.getvalue())
        self.assertIn("warning", err.getvalue())

    def test_report_lists_first_ten_errors(self):
        inv = obs.inventory(self.root, True)
        inv["errors"] = [{"path": f"error-{n}", "error": "denied"} for n in range(12)]
        report = obs.report_storage(inv)
        self.assertIn("errors : 12", report)
        self.assertIn("error-9:", report)
        self.assertNotIn("error-10:", report)

    def test_version_bounded_and_filtered(self):
        path = self.root / "version"
        path.write_bytes(b"2026-12-16 12:34 UTC\0\0")
        read = os.read
        with unittest.mock.patch.object(obs.os, "read", wraps=read) as spy:
            self.assertEqual(obs.image_version(path), "2026-12-16 12:34 UTC")
        self.assertEqual(spy.call_args.args[1], 32)
        for value in (FAKE_SNU.encode(), b"2026-12-16 12:34 UTC trailing", b"x" * 40,
                      b"2026-12-16 12:34 UTC\0" + b"\0" * 50):
            path.write_bytes(value)
            self.assertEqual(obs.image_version(path), "unrecognised format (not shown)")
        path.unlink()
        path.symlink_to(self.root / ".md")
        self.assertIn("unreadable version", obs.image_version(path))
        path.unlink()
        path.mkdir()
        self.assertEqual(obs.image_version(path), "unrecognised format (not shown)")

    def test_identity_refusal_and_fixture_override(self):
        with unittest.mock.patch.object(obs.platform, "system", return_value="Darwin"), \
                unittest.mock.patch.object(obs, "ioreg_data", return_value=ioreg_fixture()) as ioreg, \
                unittest.mock.patch.object(obs, "diskutil_info", return_value={"ParentWholeDisk": "disk12"}):
            for command in ("storage", "snapshot"):
                with self.assertRaises(SystemExit):
                    obs.main([command, str(self.root), "--allow-writable"])
            obs.inventory(self.root, True, not_a_lunii=True)
            self.assertEqual(ioreg.call_count, 2)

    def test_device_write_counter_warning(self):
        for final, warning in ((0, False), (512, True)):
            with unittest.mock.patch.object(obs.platform, "system", return_value="Darwin"), \
                    unittest.mock.patch.object(obs, "ioreg_data", side_effect=[ioreg_fixture(), ioreg_fixture(final)]), \
                    unittest.mock.patch.object(obs, "diskutil_info", return_value={"ParentWholeDisk": "disk11"}), \
                    redirect_stderr(io.StringIO()) as err:
                inv = obs.inventory(self.root, True)
            self.assertEqual(inv["device_write_counter"]["unchanged"], not warning)
            self.assertEqual(inv["device_write_counter"]["after"]["Bytes (Write)"], final)
            self.assertEqual("WARNING: DEVICE WRITE COUNTERS INCREASED" in err.getvalue(), warning)
            self.assertIn("device_write_counter", obs.report_storage(inv))

    def test_walk_and_lstat_errors_are_recorded(self):
        unreadable = self.root / ("private-" + FAKE_SNU)
        unreadable.mkdir()
        real_walk = os.walk
        def walk(*args, **kwargs):
            kwargs["onerror"](PermissionError(13, "Permission denied", str(unreadable)))
            yield from real_walk(*args, **kwargs)
        with unittest.mock.patch.object(obs.os, "walk", walk):
            inv = obs.inventory(self.root, True)
        self.assertFalse(inv["complete"])
        self.assertEqual(inv["errors"], [{"path": "private-<redacted>", "error": "Permission denied"}])
        self.assertIn("errors : 1", obs.report_storage(inv))
        real_lstat = Path.lstat
        def lstat(path, *args, **kwargs):
            if path.name == ".pi":
                raise PermissionError(13, "Permission denied", str(path))
            return real_lstat(path, *args, **kwargs)
        with unittest.mock.patch.object(Path, "lstat", lstat):
            inv = obs.inventory(self.root, True)
        self.assertFalse(inv["complete"])
        self.assertEqual(inv["errors"][0]["path"], ".pi")
        self.assertEqual(inv["errors"][0]["error"], "Permission denied")

    def test_root_classification_no_content_children(self):
        for name in (".DS_Store", "._thing", "wifi.prefs", "unknown"):
            (self.root / name).touch()
        inv = obs.inventory(self.root, True)
        self.assertEqual(inv["root_entries"]["host artefact"], {"count": 2, "names": [".DS_Store", "._thing"]})
        self.assertEqual(inv["root_entries"]["lunii"]["count"], 4)
        self.assertEqual(inv["root_entries"]["unknown"]["names"], ["unknown"])
        self.assertNotIn("0A1B2C3D", str(inv["root_entries"]))

    def test_incomplete_diff_refused_or_warned(self):
        for before in ({"files": {}}, {"files": {}, "complete": False}):
            after = {"files": {}, "complete": True}
            with self.assertRaises(SystemExit):
                obs.diff(before, after)
            with self.assertRaises(SystemExit):
                obs.diff(after, before)
            with redirect_stderr(io.StringIO()) as err:
                self.assertTrue(obs.diff(before, after, allow_incomplete=True)["incomplete"])
            self.assertIn("warning", err.getvalue())

    def test_force_refuses_dangling_output_symlink_into_observed_root(self):
        target = self.root / "new-snapshot.json"
        out = Path(self.tmp.name) / "snapshot-link.json"
        out.symlink_to(target)
        try:
            with self.assertRaises(SystemExit):
                obs.main(["snapshot", str(self.root), "-o", str(out), "--allow-writable", "--force"])
            self.assertFalse(target.exists())
        finally:
            out.unlink()

    def test_snapshot_creation_race_does_not_overwrite(self):
        out = Path(self.tmp.name) / "snapshot.json"
        real_inventory = obs.inventory
        def inventory(*args, **kwargs):
            result = real_inventory(*args, **kwargs)
            out.write_text("created concurrently")
            return result
        with unittest.mock.patch.object(obs, "inventory", inventory), self.assertRaises(FileExistsError):
            obs.main(["snapshot", str(self.root), "-o", str(out), "--allow-writable"])
        self.assertEqual(out.read_text(), "created concurrently")

    def test_overwrite_requires_force(self):
        out = Path(self.tmp.name) / "snapshot.json"
        out.write_text("original")
        argv = ["snapshot", str(self.root), "-o", str(out), "--allow-writable"]
        with self.assertRaises(SystemExit):
            obs.main(argv)
        self.assertEqual(out.read_text(), "original")
        obs.main(argv + ["--force"])
        self.assertTrue(json.loads(out.read_text())["complete"])



class SourceGuardTests(unittest.TestCase):
    def test_no_write_or_device_command_in_source(self):
        src = (HERE / "lunii_observe.py").read_text()
        for forbidden in ('"wb"', '"ab"', '"r+b"', "os.remove", "unlink(", "shutil", "dd ",
                          "diskutil erase", "write_bytes", "chmod", "libusb_open",
                          "control_transfer", "bulk_transfer", "get_string_descriptor",
                          "detach_kernel_driver", "claim_interface"):
            self.assertNotIn(forbidden, src, forbidden)
        # The only write is the snapshot JSON, outside the device by default.
        # Equivalent single-write-site guard: exclusive creation replaces write_text.
        self.assertEqual(src.count("snapshot_file.write("), 1)
        self.assertEqual(src.count('with open(out, "w" if args.force else "x")'), 1)


if __name__ == "__main__":
    unittest.main()
