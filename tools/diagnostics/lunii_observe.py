#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Read-only observation of a Lunii plugged into this computer (USB, storage).

Interoperability study (docs/installation/feasibility-study.md). This tool
never writes to the device, never sends anything to it and never reads
secrets:

  locate                   locate Lunii disks and partitions (macOS)
  usb                      list USB devices, flag Lunii candidates (VID/PID),
                           serial numbers are ALWAYS redacted
  storage <mount>          inventory of the mounted storage: file names, sizes,
                           dates; model and firmware version from the first
                           8 bytes of `.md` and hardware bytes at 0x38 only (the serial number at 0x1A and
                           the key material from 0x40 are never read)
  snapshot <mount> [-o F]  same inventory saved as JSON (default under
                           bench-results/, ignored by Git)
  diff <before> <after>    what changed between two snapshots, e.g. around an
                           official synchronisation or update

Mount the volume read-only first (macOS: `diskutil unmount <disk>` then
`diskutil mount readOnly <disk>`): the tool refuses a writable volume unless
--allow-writable, because even reading may update FAT access dates. Snapshots
are never written on the observed volume. Long digit runs (possible serial
numbers) are redacted from every printed or saved string.
"""
from __future__ import annotations

import argparse
import ctypes as C
import ctypes.util
import plistlib
import json
import os
import platform
import re
import stat
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# Known Lunii USB identities. 0483:A341 observed on v3-a (EXP, 2026-12-15).
LUNII_USB_IDS = {(0x0483, 0xA341): "Lunii (STM32 mass storage, observed on a V3)"}
# md version (0x00) + firmware version string (0x02..0x19); ends right before the serial
# number at 0x1A. The hardware version is read separately at 0x38.
MD_HEADER_BYTES = 0x1A
REDACTED = "<redacted>"
MAX_ENTRIES = 200_000  # inventory limits: beyond, the inventory is marked incomplete
MAX_DEPTH = 16
# Long digit runs may be serial numbers (the V3 serial is 14 digits): never shown.
_SERIAL_LIKE = re.compile(r"\d{10,}")


def sanitize(text: str) -> str:
    """Printable, UTF-8 safe text with serial-like digit runs redacted."""
    text = text.encode("utf-8", "backslashreplace").decode("utf-8")
    return _SERIAL_LIKE.sub(REDACTED, text)


# --- USB ------------------------------------------------------------------------

def _hex_id(value) -> int | None:
    """'0x0483', '0x0483  (STMicroelectronics)', 1155 -> int."""
    if isinstance(value, int):
        return value
    if not isinstance(value, str):
        return None
    token = value.strip().split()[0] if value.strip() else ""
    try:
        return int(token, 16)
    except ValueError:
        return None


def _redact(record: dict) -> dict:
    return {k: (REDACTED if "serial" in k.lower() else sanitize(v) if isinstance(v, str) else v)
            for k, v in record.items()}


def parse_macos_usb(data: dict) -> list[dict]:
    """Devices from `system_profiler SPUSBDataType|SPUSBHostDataType -json`."""
    found: list[dict] = []

    def walk(node):
        if isinstance(node, dict):
            keys = {k.lower(): k for k in node}
            vid_key = next((keys[k] for k in keys if "vendor" in k and "id" in k), None)
            pid_key = next((keys[k] for k in keys if "product" in k and "id" in k), None)
            if vid_key and pid_key:
                vid, pid = _hex_id(node[vid_key]), _hex_id(node[pid_key])
                if vid is not None and pid is not None:
                    vendor = next((node[keys[k]] for k in keys
                                   if k in ("manufacturer", "usbdevicekeyvendorname")), "")
                    record = {"vid": vid, "pid": pid, "name": str(node.get("_name", "")),
                              "vendor": str(vendor)}
                    if any("serial" in k for k in keys):
                        record["serial"] = REDACTED
                    found.append(_redact(record))
            for value in node.values():
                walk(value)
        elif isinstance(node, list):
            for value in node:
                walk(value)

    walk(data)
    return found


def parse_linux_sysfs(base: Path) -> list[dict]:
    """Devices from /sys/bus/usb/devices (interfaces listed by class).
    The serial attribute is never read: only its presence is reported."""
    found = []
    if not base.is_dir():
        return found
    for dev in sorted(base.iterdir()):
        try:
            def read(name, folder=dev):
                p = folder / name
                return p.read_text(errors="replace").strip() if p.exists() else ""

            vid, pid = _hex_id(read("idVendor")), _hex_id(read("idProduct"))
            if vid is None or pid is None:
                continue
            interfaces = []
            for intf in sorted(dev.glob(f"{dev.name}:*")):
                if (intf / "bInterfaceClass").exists():
                    interfaces.append({"class": read("bInterfaceClass", intf),
                                       "subclass": read("bInterfaceSubClass", intf),
                                       "protocol": read("bInterfaceProtocol", intf)})
            record = {"vid": vid, "pid": pid, "name": read("product"),
                      "vendor": read("manufacturer"), "interfaces": interfaces}
            if (dev / "serial").exists():
                record["serial"] = REDACTED
            found.append(_redact(record))
        except OSError as error:
            print(sanitize(f"USB enumeration error: {error.strerror}"), file=sys.stderr)
    return found


class DeviceDescriptor(C.Structure):
    _fields_ = [(name, kind) for name, kind in zip(
        ("bLength", "bDescriptorType", "bcdUSB", "bDeviceClass", "bDeviceSubClass",
         "bDeviceProtocol", "bMaxPacketSize0", "idVendor", "idProduct", "bcdDevice",
         "iManufacturer", "iProduct", "iSerialNumber", "bNumConfigurations"),
        (C.c_uint8, C.c_uint8, C.c_uint16, C.c_uint8, C.c_uint8, C.c_uint8,
         C.c_uint8, C.c_uint16, C.c_uint16, C.c_uint16, C.c_uint8, C.c_uint8,
         C.c_uint8, C.c_uint8))]


class EndpointDescriptor(C.Structure):
    _fields_ = [(n, C.c_uint8) for n in ("bLength", "bDescriptorType", "bEndpointAddress",
                 "bmAttributes")] + [("wMaxPacketSize", C.c_uint16)] + [
        (n, C.c_uint8) for n in ("bInterval", "bRefresh", "bSynchAddress")] + [
        ("extra", C.c_void_p), ("extra_length", C.c_int)]


class InterfaceDescriptor(C.Structure):
    _fields_ = [(n, C.c_uint8) for n in ("bLength", "bDescriptorType", "bInterfaceNumber",
        "bAlternateSetting", "bNumEndpoints", "bInterfaceClass", "bInterfaceSubClass",
        "bInterfaceProtocol", "iInterface")] + [("endpoint", C.POINTER(EndpointDescriptor)),
        ("extra", C.c_void_p), ("extra_length", C.c_int)]


class Interface(C.Structure):
    _fields_ = [("altsetting", C.POINTER(InterfaceDescriptor)), ("num_altsetting", C.c_int)]


class ConfigDescriptor(C.Structure):
    _fields_ = [("bLength", C.c_uint8), ("bDescriptorType", C.c_uint8),
        ("wTotalLength", C.c_uint16)] + [(n, C.c_uint8) for n in
        ("bNumInterfaces", "bConfigurationValue", "iConfiguration", "bmAttributes", "MaxPower")] + [
        ("interface", C.POINTER(Interface)), ("extra", C.c_void_p), ("extra_length", C.c_int)]


def load_libusb():
    candidates = [ctypes.util.find_library("usb-1.0"),
                  "/opt/homebrew/lib/libusb-1.0.dylib", "/usr/local/lib/libusb-1.0.dylib"]
    for path in candidates:
        if not path:
            continue
        try:
            lib = C.CDLL(path)
        except OSError:
            continue
        signatures = {
            "init": ([C.POINTER(C.c_void_p)], C.c_int),
            "get_device_list": ([C.c_void_p, C.POINTER(C.POINTER(C.c_void_p))], C.c_ssize_t),
            "get_device_descriptor": ([C.c_void_p, C.POINTER(DeviceDescriptor)], C.c_int),
            "get_config_descriptor": ([C.c_void_p, C.c_uint8, C.POINTER(C.POINTER(ConfigDescriptor))], C.c_int),
            "free_config_descriptor": ([C.POINTER(ConfigDescriptor)], None),
            "free_device_list": ([C.POINTER(C.c_void_p), C.c_int], None),
            "exit": ([C.c_void_p], None),
            "get_bus_number": ([C.c_void_p], C.c_uint8),
            "get_device_address": ([C.c_void_p], C.c_uint8),
            "get_device_speed": ([C.c_void_p], C.c_int),
        }
        for name, (args, result) in signatures.items():
            func = getattr(lib, "libusb_" + name)
            func.argtypes, func.restype = args, result
        return lib
    return None


def descriptor_fields(value):
    # Pointer targets and serial indices never escape the ctypes boundary.
    return {name: getattr(value, name) for name, kind in value._fields_
            if name not in ("extra", "endpoint", "interface", "iSerialNumber")}


def cached_usb_descriptors(enumerate_only=False):
    """Thin ctypes boundary: cached descriptors only, returned as plain dictionaries."""
    lib = load_libusb()
    if lib is None:
        return None
    ctx = C.c_void_p()
    if lib.libusb_init(C.byref(ctx)) != 0:
        raise RuntimeError("libusb initialization failed")
    devices = C.POINTER(C.c_void_p)()
    try:
        count = lib.libusb_get_device_list(ctx, C.byref(devices))
        if count < 0:
            raise RuntimeError(f"libusb enumeration failed: {count}")
        try:
            result = []
            if enumerate_only:
                return result
            for index in range(count):
                dev = devices[index]
                desc = DeviceDescriptor()
                if lib.libusb_get_device_descriptor(dev, C.byref(desc)) != 0:
                    raise RuntimeError("cached device descriptor unavailable")
                record = descriptor_fields(desc)
                record.update(serial_string=bool(desc.iSerialNumber),
                    bus=lib.libusb_get_bus_number(dev), address=lib.libusb_get_device_address(dev),
                    speed=lib.libusb_get_device_speed(dev), configurations=[])
                for number in range(desc.bNumConfigurations):
                    config = C.POINTER(ConfigDescriptor)()
                    if lib.libusb_get_config_descriptor(dev, number, C.byref(config)) != 0:
                        raise RuntimeError("cached configuration descriptor unavailable")
                    try:
                        cfg = descriptor_fields(config.contents)
                        cfg["interfaces"] = []
                        for i in range(config.contents.bNumInterfaces):
                            interface = config.contents.interface[i]
                            alts = []
                            for j in range(interface.num_altsetting):
                                alt = interface.altsetting[j]
                                item = descriptor_fields(alt)
                                item["endpoints"] = [descriptor_fields(alt.endpoint[k])
                                                     for k in range(alt.bNumEndpoints)]
                                alts.append(item)
                            cfg["interfaces"].append({"altsettings": alts})
                        record["configurations"].append(cfg)
                    finally:
                        lib.libusb_free_config_descriptor(config)
                result.append(record)
            return result
        finally:
            lib.libusb_free_device_list(devices, 1)
    finally:
        lib.libusb_exit(ctx)


USB_CLASSES = {1: "Audio", 2: "Communications", 3: "HID", 8: "Mass storage",
               9: "Hub", 10: "CDC data", 254: "Application specific", 255: "Vendor specific"}


def format_usb(devices):
    for dev in devices:
        dev.update(vid=dev["idVendor"], pid=dev["idProduct"], name="", vendor="")
        dev["class_name"] = USB_CLASSES.get(dev["bDeviceClass"], "Other")
        for cfg in dev["configurations"]:
            cfg["max_power_ma"] = cfg["MaxPower"] * (8 if dev["bcdUSB"] >= 0x0300 else 2)
            for interface in cfg["interfaces"]:
                for alt in interface["altsettings"]:
                    alt["class_name"] = USB_CLASSES.get(alt["bInterfaceClass"], "Other")
                    for ep in alt["endpoints"]:
                        ep["address"] = f"0x{ep['bEndpointAddress']:02x}"
                        ep["direction"] = "IN" if ep["bEndpointAddress"] & 128 else "OUT"
                        ep["transfer_type"] = ("control", "isochronous", "bulk", "interrupt")[ep["bmAttributes"] & 3]
    return devices


def list_usb():
    if platform.system() not in ("Darwin", "Linux"):
        raise SystemExit("unsupported system")
    devices = cached_usb_descriptors()
    if devices is None:
        print("tool limitation: libusb not available, endpoints not listed", file=sys.stderr)
        return []
    if not devices:
        print("No USB descriptors visible to libusb. Device presence is unknown.", file=sys.stderr)
    devices = format_usb(devices)
    if platform.system() == "Darwin":
        try:
            names = ioreg_names(ioreg_data())
        except (OSError, subprocess.SubprocessError, ValueError):
            names = {}
        for dev in devices:
            name, vendor = names.get((dev["vid"], dev["pid"], dev.get("address")),
                                     names.get((dev["vid"], dev["pid"]), ("", "")))
            dev["name"], dev["vendor"] = sanitize(name), sanitize(vendor)
    return devices


def ioreg_names(data):
    """Product and vendor strings that macOS already read, keyed by (vid, pid[, address]).
    The serial string is never taken."""
    names = {}

    def walk(nodes):
        for node in nodes:
            if node.get("IOObjectClass", "IOUSBHostDevice") == "IOUSBHostDevice" and "idVendor" in node:
                value = (str(node.get("USB Product Name", "")), str(node.get("USB Vendor Name", "")))
                names[(node["idVendor"], node.get("idProduct"), node.get("USB Address"))] = value
                names.setdefault((node["idVendor"], node.get("idProduct")), value)
            walk(node.get("IORegistryEntryChildren", []))

    walk(data)
    return names


def run_plist(command):
    result = subprocess.run(command, capture_output=True, check=True, timeout=60)
    if not result.stdout.strip():
        if command[0] == "ioreg":
            raise OSError("IORegistry returned no USB data. Check accessory access and cable. "
                          "Device presence is unknown.")
        raise OSError("diskutil returned no volume data")
    return plistlib.loads(result.stdout)


def ioreg_data():
    return run_plist(["ioreg", "-a", "-r", "-c", "IOUSBHostDevice", "-l"])


def diskutil_info(target):
    return run_plist(["diskutil", "info", "-plist", str(target)])


def safe_value(value):
    if isinstance(value, str):
        return sanitize(value)
    if isinstance(value, dict):
        return {sanitize(str(k)): safe_value(v) for k, v in value.items()}
    if isinstance(value, list):
        return [safe_value(v) for v in value]
    return value


def lunii_ioreg(data):
    """Allowlist public properties from each Lunii subtree; never copy serial keys."""
    def walk(nodes):
        for node in nodes:
            yield node
            yield from walk(node.get("IORegistryEntryChildren", []))

    found = []
    for node in walk(data):
        if node.get("IOObjectClass", "IOUSBHostDevice") != "IOUSBHostDevice":
            continue
        if (node.get("idVendor"), node.get("idProduct")) != (1155, 41793):
            continue
        record = {"location_id": node.get("locationID"), "speed": node.get("UsbLinkSpeed"),
                  "interfaces": [], "scsi": {}, "media": [], "statistics": {}}
        for child in walk([node]):
            # Only the interface objects themselves: macOS driver nubs below them
            # (IOUSBMassStorage*Nub) repeat bInterfaceClass and must not be counted.
            if child.get("IOObjectClass") == "IOUSBHostInterface":
                record["interfaces"].append({k: child[k] for k in
                    ("bInterfaceNumber", "bAlternateSetting", "bInterfaceClass",
                     "bInterfaceSubClass", "bInterfaceProtocol") if k in child})
            for key in ("Vendor Identification", "Product Identification", "Product Revision Level"):
                if key in child:
                    record["scsi"][key] = child[key]
            if "BSD Name" in child:
                record["media"].append({k: child[k] for k in
                    ("BSD Name", "Whole", "Size", "Content") if k in child})
            stats = (child.get("Statistics", {})
                     if child.get("IOObjectClass", "IOBlockStorageDriver") == "IOBlockStorageDriver"
                     else {})
            for key in ("Bytes (Read)", "Bytes (Write)", "Operations (Read)", "Operations (Write)",
                        "Errors (Read)", "Errors (Write)"):
                if key in stats:
                    record["statistics"][key] = stats[key]
        found.append(safe_value(record))
    return found


def locate():
    devices = lunii_ioreg(ioreg_data())
    for dev in devices:
        for media in dev["media"]:
            if not media.get("Whole"):
                info = diskutil_info(media["BSD Name"])
                media["volume"] = {key: info[key] for key in
                    ("MountPoint", "WritableVolume", "ReadOnlyVolume", "FilesystemType", "VolumeName")
                    if key in info}
    return safe_value(devices)


def storage_identity(mount, not_a_lunii):
    if platform.system() != "Darwin":
        print("warning: device identity was not verified on this system", file=sys.stderr)
        return None
    if not_a_lunii:
        return None
    devices = lunii_ioreg(ioreg_data())
    parent = diskutil_info(mount).get("ParentWholeDisk")
    for dev in devices:
        if parent and any(m.get("Whole") is True and m["BSD Name"] == parent for m in dev["media"]):
            return parent, dev["statistics"]
    raise SystemExit("refused: mount does not belong to a Lunii")


def write_counters(stats):
    return {k: stats[k] for k in ("Bytes (Write)", "Operations (Write)") if k in stats}


def annotate(devices: list[dict]) -> list[dict]:
    for d in devices:
        d["lunii"] = LUNII_USB_IDS.get((d["vid"], d["pid"]), "")
    return devices


# --- Storage --------------------------------------------------------------------

def md_header(path: Path, onerror=None) -> dict:
    """Model and firmware version from the first bytes of `.md` (Lunii.QT layout).

    V3: byte 0 = md version (6 or 7), bytes 0x02..0x19 = firmware version as a
    NUL-terminated ASCII string ("3.1.5", EXP on a real V3, 2026-12-16; Lunii_v3.RE
    layout). Lunii.QT's reading (one ASCII digit at 2, 4 and 6) is kept as a fallback.
    V1/V2: little-endian md version 1..5 (not decoded further). An unbuffered read
    of [0x00, 0x1A) and an 8-byte positional read at 0x38 never request the serial
    number (0x1A..0x31) or key material (0x40+). Symlinks and non-regular files are
    refused."""
    flags = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK
    try:
        fd = os.open(path, flags)
    except OSError as error:
        if onerror:
            onerror(error)
        return {"model": f"unreadable .md ({error.strerror})", "md_bytes_read": 0}
    try:
        if not stat.S_ISREG(os.fstat(fd).st_mode):
            return {"model": "refused: .md is not a regular file", "md_bytes_read": 0}
        head = os.read(fd, MD_HEADER_BYTES)
        hardware = os.pread(fd, 8, 0x38)
    finally:
        os.close(fd)
    info = {"md_bytes_read": len(head)}
    if len(hardware) == 8:
        # Two little-endian u32 values at 0x38/0x3C (EXP 2026-12-16: raw 01000000 10000000
        # on a V3, which Lunii_v3.RE writes "v1.10": minor shown in hex). Meaning: HYP.
        info.update(hardware="%d.%x" % (int.from_bytes(hardware[:4], "little"),
                                        int.from_bytes(hardware[4:], "little")),
                    hardware_raw=hardware.hex(), hardware_status="HYP")
    if len(head) < 2:
        info["model"] = "unknown (.md too short)"
        return info
    md16 = int.from_bytes(head[:2], "little")
    if head[0] in (6, 7) and len(head) >= 7:
        info["model"] = "V3 (md version %d)" % head[0]
        text = head[2:].split(b"\0", 1)[0]
        if re.fullmatch(rb"\d{1,3}(\.\d{1,3}){1,3}", text):
            info["firmware"] = text.decode("ascii")
        else:
            digits = [head[i] - 0x30 for i in (2, 4, 6)]
            if all(0 <= d <= 9 for d in digits):
                info["firmware"] = "%d.%d.%d" % tuple(digits)
    elif 1 <= md16 <= 5:
        info["model"] = "V1/V2 (md version %d)" % md16
    else:
        info["model"] = "unknown (md version %d)" % md16
    return info


def volume_read_only(mount: Path) -> bool | None:
    try:
        return bool(os.statvfs(mount).f_flag & os.ST_RDONLY)
    except (OSError, AttributeError):
        return None


def inventory(mount: Path, allow_writable: bool = False, not_a_lunii: bool = False) -> dict:
    """Names, sizes and dates of every file; contents are never read (except
    the two `.md` ranges and bounded image date above). Symlinks are listed, never followed. A writable
    volume is refused unless allow_writable (reads may update FAT dates)."""
    if not mount.is_dir():
        raise SystemExit(sanitize(f"not a directory: {mount}"))
    read_only = volume_read_only(mount)
    if read_only is not True and not allow_writable:
        raise SystemExit("volume is not mounted read-only: remount it read-only "
                         "(macOS: diskutil mount readOnly <disk>) or pass --allow-writable")
    identity = storage_identity(mount, not_a_lunii)
    files, complete, errors, skipped = {}, True, [], []
    roots = {"lunii": [], "third-party tool": [], "host artefact": [], "unknown": []}

    def record_error(error):
        nonlocal complete
        path = Path(error.filename) if error.filename else mount
        try:
            relative = path.relative_to(mount).as_posix()
        except ValueError:
            relative = "(outside root)"
        entry = {"path": sanitize(relative), "error": sanitize(error.strerror or str(error))}
        # A host artefact the host itself refuses to list (macOS protects
        # .Spotlight-V100) is not device data: note it, keep the inventory complete.
        if (isinstance(error, PermissionError)
                and root_classification(relative.split("/", 1)[0]) == "host artefact"):
            skipped.append(entry)
            return
        complete = False
        errors.append(entry)
    base_depth = len(mount.parts)
    for dirpath, dirnames, filenames in os.walk(mount, followlinks=False, onerror=record_error):
        if Path(dirpath) == mount:
            for name in sorted(dirnames + filenames):
                roots[root_classification(name)].append(sanitize(name))
        if len(Path(dirpath).parts) - base_depth >= MAX_DEPTH:
            dirnames.clear()
            complete = False
        dirnames.sort()
        for name in sorted(filenames):
            if len(files) >= MAX_ENTRIES:
                complete = False
                break
            p = Path(dirpath) / name
            try:
                st = p.lstat()
            except OSError as error:
                record_error(error)
                continue
            files[sanitize(p.relative_to(mount).as_posix())] = {
                "size": st.st_size, "mtime": int(st.st_mtime),
                **({"symlink": True} if stat.S_ISLNK(st.st_mode) else {})}
    md = mount / ".md"
    top = {}
    for rel, meta in files.items():
        head = rel.split("/", 1)[0] if "/" in rel else "(root)"
        entry = top.setdefault(head, {"files": 0, "bytes": 0})
        entry["files"] += 1
        entry["bytes"] += meta["size"]
    md_info = None
    try:
        md.lstat()
    except FileNotFoundError:
        pass
    except OSError as error:
        record_error(error)
    else:
        try:
            md_info = md_header(md, onerror=record_error)
            if "hardware_raw" in md_info:
                # Separate hex bytes so numeric hex survives serial-run redaction.
                md_info["hardware_raw"] = bytes.fromhex(md_info["hardware_raw"]).hex(" ")
        except OSError as error:
            record_error(error)
    try:
        version = image_version(mount / "version", onerror=record_error)
    except OSError as error:
        record_error(error)
        version = None
    counter = None
    if identity:
        parent, initial = identity
        current = next((dev["statistics"] for dev in lunii_ioreg(ioreg_data())
                        if any(m.get("Whole") is True and m["BSD Name"] == parent for m in dev["media"])), {})
        before, after = write_counters(initial), write_counters(current)
        counter = {"before": before, "after": after,
                   "unchanged": before == after if len(before) == len(after) == 2 else False}
        if any(after.get(k, 0) > v for k, v in before.items()):
            print("WARNING: DEVICE WRITE COUNTERS INCREASED DURING INVENTORY", file=sys.stderr)
    return safe_value({
        "errors": errors,
        "skipped_host_artefacts": skipped,
        "root_entries": {k: {"count": len(v), "names": v} for k, v in roots.items()},
        "version": version,
        "device_write_counter": counter,
        "taken_at": int(time.time()),
        "read_only_mount": read_only,
        "complete": complete,
        "md": md_info,
        "summary": top,
        "files": files,
    })


# Archived application and BL 3.0 filenames. A name alone cannot prove installation.
UPDATE_NAMES = {
    "fa.bin.tmp": "download staging",
    "fa.bin": "update candidate",
    "fa_d.bin": "loader intermediate, sensitive",
    "fad.bin": "alternate spelling in community notes",
}
LUNII_ROOT = set(".md .pi .cfg .bgt .logo .nm version uplugged wifi.prefs cmd .content etc".split())
# Written by third-party tools, not by the Lunii: Lunii.QT keeps hidden stories there.
TOOL_ROOT = {".pi.hidden": "Lunii.QT", ".content.hidden": "Lunii.QT"}
HOST_ROOT = {".fseventsd", ".Spotlight-V100", ".Trashes", ".DS_Store", "System Volume Information"}


def root_classification(name):
    if name in LUNII_ROOT or name.lower() in UPDATE_NAMES:
        return "lunii"
    if name in TOOL_ROOT:
        return "third-party tool"
    return "host artefact" if name in HOST_ROOT or name.startswith("._") else "unknown"


def image_version(path, onerror=None):
    try:
        fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    except FileNotFoundError:
        return None
    except OSError as error:
        if onerror:
            onerror(error)
        return sanitize(f"unreadable version ({error.strerror})")
    try:
        if not stat.S_ISREG(os.fstat(fd).st_mode):
            return "unrecognised format (not shown)"
        data = os.read(fd, 32)
        size = os.fstat(fd).st_size
    finally:
        os.close(fd)
    if size <= 32 and re.fullmatch(rb"[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2} UTC\x00*", data):
        return data.rstrip(b"\x00").decode("ascii")
    return "unrecognised format (not shown)"


def output_outside(mount: Path, output: Path) -> bool:
    """True when the snapshot destination is not on the observed volume."""
    mount_r = mount.resolve()
    out_r = output.resolve()  # Also resolve a dangling final symlink before creation.
    return mount_r != out_r and mount_r not in out_r.parents


def diff(before: dict, after: dict, allow_incomplete=False) -> dict:
    incomplete = before.get("complete") is not True or after.get("complete") is not True
    if incomplete and not allow_incomplete:
        raise SystemExit("refused: incomplete snapshot; pass --allow-incomplete")
    if incomplete:
        print("warning: comparing incomplete snapshots", file=sys.stderr)
    a, b = before["files"], after["files"]
    return {
        **({"incomplete": True} if incomplete else {}),
        "added": sorted(set(b) - set(a)),
        "removed": sorted(set(a) - set(b)),
        "changed": sorted(k for k in set(a) & set(b) if a[k] != b[k]),
        "md_before": before.get("md"),
        "md_after": after.get("md"),
    }


def report_storage(inv: dict) -> str:
    lines = []
    ro = inv["read_only_mount"]
    lines.append("volume : " + {True: "read-only", False: "WRITABLE (prefer a read-only mount)",
                                None: "mount mode unknown"}[ro])
    md = inv["md"]
    lines.append("no .md: not a Lunii storage root?" if md is None else
                 f"model  : {md['model']}" + (f", firmware {md['firmware']}" if "firmware" in md else ""))
    for head, entry in sorted(inv["summary"].items()):
        lines.append(f"  {sanitize(head):24} {entry['files']:6} files {entry['bytes']:12} bytes")
    lines.append(f"total  : {len(inv['files'])} files" +
                 ("" if inv.get("complete", False) else " (INCOMPLETE: errors or limits reached)"))
    for path, meta in inv["files"].items():
        role = UPDATE_NAMES.get(path.lower())
        if role and not meta.get("symlink"):
            lines.append(f"note   : {path} present ({role}, contents never read by this tool)")
    lines.append(f"errors : {len(inv.get('errors', []))}")
    for error in inv.get("errors", [])[:10]:
        lines.append(f"  {error['path']}: {error['error']}")
    for category, entries in inv.get("root_entries", {}).items():
        lines.append(f"{category}: {entries['count']} ({', '.join(entries['names'])})")
    lines.append(f"image version: {inv.get('version')}")
    lines.append(f"device_write_counter: {inv.get('device_write_counter')}")
    if md and "hardware" in md:
        lines.append(f"hardware: {md['hardware']} (HYP), raw {md['hardware_raw']}")
    return sanitize("\n".join(lines))


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("locate")
    u = sub.add_parser("usb")
    u.add_argument("--json", action="store_true")
    s = sub.add_parser("storage")
    s.add_argument("mount", type=Path)
    s.add_argument("--json", action="store_true")
    s.add_argument("--allow-writable", action="store_true")
    sn = sub.add_parser("snapshot")
    sn.add_argument("mount", type=Path)
    sn.add_argument("-o", "--output", type=Path)
    sn.add_argument("--allow-writable", action="store_true")
    s.add_argument("--not-a-lunii", action="store_true")
    sn.add_argument("--not-a-lunii", action="store_true")
    sn.add_argument("--force", action="store_true")
    d = sub.add_parser("diff")
    d.add_argument("--allow-incomplete", action="store_true")
    d.add_argument("before", type=Path)
    d.add_argument("after", type=Path)
    args = ap.parse_args(argv)

    if args.cmd == "locate":
        print(json.dumps(safe_value(locate()), indent=2))
        return 0
    if args.cmd == "usb":
        devices = annotate(list_usb())
        if args.json:
            print(json.dumps(safe_value(devices), indent=2, ensure_ascii=False))
        else:
            for dev in devices:
                flag = f"  <- {dev['lunii']}" if dev["lunii"] else ""
                print(f"{dev['vid']:04x}:{dev['pid']:04x} {sanitize(dev['name'])} "
                      f"({sanitize(dev['vendor'])}){flag}")
                print(json.dumps(safe_value(dev), indent=2))
            if devices and not any(dev["lunii"] for dev in devices):
                print("no known Lunii USB identity found (is the storyteller plugged and switched on?)")
        return 0
    if args.cmd in ("storage", "snapshot"):
        out = None
        if args.cmd == "snapshot":
            out = args.output or ROOT / "bench-results" / f"storage-{int(time.time())}.json"
            if not output_outside(args.mount, out):
                raise SystemExit("refused: the snapshot must not be written on the observed volume")
            if out.exists() and not args.force:
                raise SystemExit("refused: snapshot exists; pass --force")
        inv = inventory(args.mount, args.allow_writable, args.not_a_lunii)
        if args.cmd == "storage":
            print(json.dumps(safe_value(inv), indent=2) if args.json else report_storage(inv))
            return 0
        out.parent.mkdir(parents=True, exist_ok=True)
        with open(out, "w" if args.force else "x") as snapshot_file:
            snapshot_file.write(json.dumps(safe_value(inv), indent=2))
        print(sanitize(f"snapshot written: {out}"))
        return 0
    result = diff(json.loads(args.before.read_text()), json.loads(args.after.read_text()), args.allow_incomplete)
    print(json.dumps(safe_value(result), indent=2))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, subprocess.SubprocessError, plistlib.InvalidFileException,
            json.JSONDecodeError) as error:
        sys.exit(sanitize(str(error)))
    except SystemExit as error:
        if isinstance(error.code, str):
            sys.exit(sanitize(error.code))
        raise
