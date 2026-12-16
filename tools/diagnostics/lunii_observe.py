#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Read-only observation of a Lunii plugged into this computer (USB, storage).

Interoperability study (docs/installation/feasibility-study.md). This tool
never writes to the device, never sends anything to it and never reads
secrets:

  usb                      list USB devices, flag Lunii candidates (VID/PID),
                           serial numbers are ALWAYS redacted
  storage <mount>          inventory of the mounted storage: file names, sizes,
                           dates; model and firmware version from the first
                           8 bytes of `.md` ONLY (the serial number at 0x1A and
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
MD_HEADER_BYTES = 8  # md version + firmware version; nothing beyond is read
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
        except OSError:
            continue  # device unplugged during enumeration
    return found


def list_usb() -> list[dict]:
    system = platform.system()
    if system == "Darwin":
        devices: list[dict] = []
        for datatype in ("SPUSBHostDataType", "SPUSBDataType"):
            try:
                out = subprocess.run(["system_profiler", datatype, "-json"], capture_output=True,
                                     text=True, timeout=60).stdout
                devices += parse_macos_usb(json.loads(out or "{}"))
            except (OSError, subprocess.TimeoutExpired, json.JSONDecodeError):
                continue
        unique = {(d["vid"], d["pid"], d["name"]): d for d in devices}
        return list(unique.values())
    if system == "Linux":
        return parse_linux_sysfs(Path("/sys/bus/usb/devices"))
    raise SystemExit(f"unsupported system: {system}")


def annotate(devices: list[dict]) -> list[dict]:
    for d in devices:
        d["lunii"] = LUNII_USB_IDS.get((d["vid"], d["pid"]), "")
    return devices


# --- Storage --------------------------------------------------------------------

def md_header(path: Path) -> dict:
    """Model and firmware version from the first bytes of `.md` (Lunii.QT layout).

    V3: byte 0 = md version (6 or 7), bytes 2/4/6 = ASCII digits of the firmware
    version. V1/V2: little-endian md version 1..5 (firmware version lies after
    the header and is not decoded here). Exactly MD_HEADER_BYTES are requested
    from the OS, unbuffered, so this process never holds the serial number
    (0x1A) or key material (0x40). Symlinks and non-regular files are refused."""
    flags = os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0)
    try:
        fd = os.open(path, flags)
    except OSError as error:
        return {"model": f"unreadable .md ({error.strerror})", "md_bytes_read": 0}
    try:
        if not stat.S_ISREG(os.fstat(fd).st_mode):
            return {"model": "refused: .md is not a regular file", "md_bytes_read": 0}
        head = os.read(fd, MD_HEADER_BYTES)
    finally:
        os.close(fd)
    info = {"md_bytes_read": len(head)}
    if len(head) < 2:
        info["model"] = "unknown (.md too short)"
        return info
    md16 = int.from_bytes(head[:2], "little")
    if head[0] in (6, 7) and len(head) >= 7:
        digits = [head[i] - 0x30 for i in (2, 4, 6)]
        info["model"] = "V3 (md version %d)" % head[0]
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


def inventory(mount: Path, allow_writable: bool = False) -> dict:
    """Names, sizes and dates of every file; contents are never read (except
    the `.md` header above). Symlinks are listed, never followed. A writable
    volume is refused unless allow_writable (reads may update FAT dates)."""
    if not mount.is_dir():
        raise SystemExit(f"not a directory: {mount}")
    read_only = volume_read_only(mount)
    if read_only is not True and not allow_writable:
        raise SystemExit("volume is not mounted read-only: remount it read-only "
                         "(macOS: diskutil mount readOnly <disk>) or pass --allow-writable")
    files, complete = {}, True
    base_depth = len(mount.parts)
    for dirpath, dirnames, filenames in os.walk(mount, followlinks=False):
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
            except OSError:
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
    return {
        "taken_at": int(time.time()),
        "read_only_mount": read_only,
        "complete": complete,
        "md": md_header(md) if md.is_symlink() or md.exists() else None,
        "summary": top,
        "files": files,
    }


def output_outside(mount: Path, output: Path) -> bool:
    """True when the snapshot destination is not on the observed volume."""
    mount_r = mount.resolve()
    out_r = output.resolve() if output.exists() else output.parent.resolve() / output.name
    return mount_r != out_r and mount_r not in out_r.parents


def diff(before: dict, after: dict) -> dict:
    a, b = before["files"], after["files"]
    return {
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
                 ("" if inv.get("complete", True) else " (INCOMPLETE: limits reached)"))
    if "fa.bin" in inv["files"]:
        lines.append("note   : fa.bin present (official update file, never read by this tool)")
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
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
    d = sub.add_parser("diff")
    d.add_argument("before", type=Path)
    d.add_argument("after", type=Path)
    args = ap.parse_args(argv)

    if args.cmd == "usb":
        devices = annotate(list_usb())
        if args.json:
            print(json.dumps(devices, indent=2, ensure_ascii=False))
        else:
            for dev in devices:
                flag = f"  <- {dev['lunii']}" if dev["lunii"] else ""
                print(f"{dev['vid']:04x}:{dev['pid']:04x} {sanitize(dev['name'])} "
                      f"({sanitize(dev['vendor'])}){flag}")
            if not any(dev["lunii"] for dev in devices):
                print("no known Lunii USB identity found (is the storyteller plugged and switched on?)")
        return 0
    if args.cmd in ("storage", "snapshot"):
        out = None
        if args.cmd == "snapshot":
            out = args.output or ROOT / "bench-results" / f"storage-{int(time.time())}.json"
            if not output_outside(args.mount, out):
                raise SystemExit("refused: the snapshot must not be written on the observed volume")
        inv = inventory(args.mount, args.allow_writable)
        if args.cmd == "storage":
            print(json.dumps(inv, indent=2) if args.json else report_storage(inv))
            return 0
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(json.dumps(inv, indent=2))
        print(f"snapshot written: {out}")
        return 0
    result = diff(json.loads(args.before.read_text()), json.loads(args.after.read_text()))
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
