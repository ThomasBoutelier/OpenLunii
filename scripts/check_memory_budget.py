# SPDX-License-Identifier: GPL-3.0-only
"""Budget a GNU ld image using PT_LOAD spans and live GNU map input sections."""
import argparse
import fnmatch
import json
from pathlib import Path
import re
import subprocess


def measure(headers, link_map, budget):
    regions = budget["regions"]
    used = dict.fromkeys(regions, 0)
    backed = []

    def account(address, size):
        for name, spec in regions.items():
            origin = int(spec["origin"], 0)
            end = address + size - origin
            if origin <= address and end <= spec["capacity"]:
                used[name] = max(used[name], end)
                return name
        raise ValueError(f"segment outside regions at {address:#x} (+{size})")

    for line in headers.splitlines():
        fields = line.split()
        if fields[:1] != ["LOAD"]:
            continue
        vma, lma, filesz, memsz = (int(s, 16) for s in fields[2:6])
        if memsz:
            account(vma, memsz)
        if filesz:
            if account(lma, filesz) not in budget["load_regions"]:
                raise ValueError(f"load image outside {budget['load_regions']}")
            backed.append((vma, vma + filesz))
    if not backed:
        raise ValueError("missing file-backed LOAD segments")

    _, marker, live = link_map.partition("Linker script and memory map")
    if not marker:
        raise ValueError("missing live section map")
    components = budget["components"]
    sizes = dict.fromkeys(components, 0)
    # ld wraps long section names onto the preceding line.
    member = re.compile(r"^[ \t]+(?:\.\S+[ \t]+)?(0x\w+)\s+(0x\w+)[ \t]+"
                        r"(?:\S*/)?libopenlunii_app_target\.a\(([^)]+)\)$", re.M)
    for address, length, obj in member.findall(live):
        start, size = int(address, 16), int(length, 16)
        if size and any(lo <= start and start + size <= hi for lo, hi in backed):
            group = next((name for name, spec in components.items()
                          if any(fnmatch.fnmatchcase(obj, pat) for pat in spec["objects"])), None)
            if group is None:
                raise ValueError(f"unclassified object: {obj}")
            sizes[group] += size
    if not all(sizes.values()):
        raise ValueError(f"missing live component in link map: {sizes}")
    rows = [(n, v, regions[n]["limit"]) for n, v in used.items()]
    rows.extend((n, v, components[n]["limit"]) for n, v in sizes.items())
    for name, required in budget["stacks"].items():
        match = re.search(rf"^{re.escape(name)}\s+0x\w+\s+(0x\w+)", live, re.M)
        if not match or int(match[1], 16) != required:
            raise ValueError(f"{name} must reserve {required} bytes")
        rows.append((name, required, required))
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--readelf", required=True)
    parser.add_argument("elf")
    parser.add_argument("map", type=Path)
    parser.add_argument("budget", type=Path)
    parser.add_argument("--report-only", action="store_true",
                        help="print the table and overruns but always exit 0 (optional budgets)")
    args = parser.parse_args()
    headers = subprocess.check_output([args.readelf, "-lW", args.elf], text=True)
    rows = measure(headers, args.map.read_text(), json.loads(args.budget.read_text()))
    print(f"{'Budget (bytes)':18} {'Used':>8} {'Limit':>8} {'Margin':>8}")
    for name, used, limit in rows:
        print(f"{name:18} {used:8} {limit:8} {limit-used:8}")
    over = [name for name, used, limit in rows if used > limit]
    if over:
        print(("NOTE (optional budget): " if args.report_only else "OVER BUDGET: ") + ", ".join(over))
    return 0 if args.report_only else int(bool(over))


if __name__ == "__main__":
    raise SystemExit(main())
