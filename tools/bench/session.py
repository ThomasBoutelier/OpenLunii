# SPDX-License-Identifier: GPL-3.0-only
"""Collect local evidence for an OpenLunii bench session."""
import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import termios

import diagnose
import uart_log


ROOT = Path(__file__).resolve().parents[2]
RESULTS = ROOT / "bench-results"
PROBE = ROOT / "tools/bench/lunii_probe.py"
LOADER = ROOT / "tools/firmware-flash/run-in-ram.sh"
CHECK = ROOT / "scripts/check_elf_regions.py"
READELF = ROOT / ".toolchain/arm-gnu-toolchain/bin/arm-none-eabi-readelf"
STAMP = r"[0-9]{8}T[0-9]{12}Z"


def stamp():
    return datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")


def session_dir(args):
    if not re.fullmatch(r"[a-zA-Z0-9_-]+", args.name):
        raise ValueError("Invalid device name")
    device = RESULTS / args.name
    if args.session:
        if not re.fullmatch(STAMP, args.session) or not (device / args.session).is_dir():
            raise ValueError("Unknown session")
        return device / args.session
    sessions = sorted(p for p in device.glob("*") if re.fullmatch(STAMP, p.name) and p.is_dir())
    if args.cmd != "identify" and sessions:
        return sessions[-1]
    if args.cmd == "report":
        raise ValueError("No recorded session for this device")
    directory = device / stamp()
    directory.mkdir(parents=True, mode=0o700)
    return directory


def logged(command, path, **kwargs):
    with path.open("x") as out:
        return subprocess.run(command, stdout=out, stderr=subprocess.STDOUT, **kwargs).returncode


def identify(directory, prefix):
    result = subprocess.run([sys.executable, "-I", str(PROBE), "identify", "--json",
                             "--log", str(directory / f"{prefix}-probe.log")], capture_output=True)
    if result.stderr:
        (directory / f"{prefix}-errors.log").write_bytes(result.stderr)
        sys.stderr.buffer.write(result.stderr)
    if result.stdout:
        identity = json.loads(result.stdout)
        (directory / f"{prefix}-identity.json").write_bytes(result.stdout)
        print(identity["verdict"])
        for reason in identity["reasons"]:
            print(reason)
        if result.returncode == 0 and identity.get("ok_for_ram") is True:
            return 0
    return result.returncode or 3


def bringup(args, directory, prefix):
    names = {args.elf.name, args.elf.resolve().name}
    if "lunii-v3-hello-watch-ram.elf" in names:
        raise ValueError("Watch requires an attached debugger. This UART session detaches GDB.")
    hello = "lunii-v3-hello-ram.elf" in names
    rc = logged([sys.executable, "-I", CHECK, "--readelf", READELF, args.elf,
                 "0x20000000-0x20040000"], directory / f"{prefix}-elf.log")
    if rc:
        return rc
    rc = identify(directory, prefix)
    if rc:
        return rc
    if not args.yes:
        # A read-protected V3 needs a distinct confirmation (ADR 0013).
        expected = f"v3:{args.name}"
        prompt = "Read-protected V3, RAM only. Type 'v3:<device name>' to load RAM: "
        if not sys.stdin.isatty() or input(prompt) != expected:
            raise ValueError("RAM load cancelled")
    env = dict(os.environ, OL_SKIP_IDENTIFY="0", TMPDIR=str(directory))
    env.pop("OL_TARGET", None)
    port = uart_log.select_port(args.port)
    with uart_log.connection(port, args.baud) as fd:
        rc = logged(["bash", LOADER, args.elf], directory / f"{prefix}-loader.log", env=env)
        if rc:
            return rc
        kind = "hello" if hello else "bringup"
        with (directory / f"{prefix}-{kind}-console.log").open("x") as out:
            uart_log.capture(fd, out, args.seconds, () if hello else ("s", "v"))
    return 0


def report(directory):
    findings, rows = [], []
    lines = [f"# Bench report for {directory.parent.name}", "", f"Session `{directory.name}`", "",
             "## Identification", ""]
    for path in sorted(directory.glob("*-identity.json")):
        identity = json.loads(path.read_text())
        lines += [f"- [{path.name}]({path.name}) — {identity['verdict']}"]
        for label, key, fmt in (("DEV_ID", "dev_id", "#05x"), ("Flash (KiB)", "flash_kib", "d"),
                                ("RDP", "rdp", "#04x")):
            if identity.get(key) is not None:
                lines.append(f"  - {label}: {identity[key]:{fmt}}")
        lines.extend(f"  - {item}" for item in identity["reasons"] + identity["notes"])
        findings.extend(diagnose.diagnostics(identity=identity))
    lines += ["", "## Logs", ""]
    for path in sorted(directory.iterdir()):
        if path.suffix != ".log" and not path.name.startswith("openocd-lunii-"):
            continue
        lines.append(f"- [{path.name}]({path.name})")
        data = path.read_text(errors="replace")
        if path.name.endswith("-console.log"):
            findings.extend(diagnose.diagnostics(console=data, ran=path.name.endswith("-bringup-console.log")))
            if path.name.endswith("-hello-console.log"):
                payload = [diagnose.STAMP.sub("", line) for line in data.splitlines()]
                ticks = [line for line in payload if line.startswith("tick ")]
                if (payload.count("=== OpenLunii hello (RAM, UART only) ===") != 1
                        or len(ticks) < 3
                        or any(line != f"tick {i}" for i, line in enumerate(ticks, 1))):
                    findings.append("Hello: expected one banner and consecutive ticks from 1 through at least 3.")
            rows.extend(diagnose.transitions(data))
        elif path.name != "notes.log":
            findings.extend(diagnose.diagnostics(path.name + "\n" + data))
    if (directory / "notes.log").exists():
        lines += ["", "## Physical actions", "", (directory / "notes.log").read_text()]
    diagnose.write_csv(directory / "gpio.csv", rows)
    lines += ["", "## Observed GPIO inputs", "", "[Transitions in capture order](gpio.csv)", ""]
    for pin in sorted({row[0] for row in rows}):
        lines.append(f"- {pin}: {sum(row[0] == pin for row in rows)} transition(s)")
    lines += ["", "## Diagnostics", ""]
    lines.extend(f"- {message}" for message in dict.fromkeys(findings))
    if not findings:
        lines.append("No matching diagnostic in the available logs.")
    (directory / "report.md").write_text("\n".join(lines) + "\n")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--name", required=True)
    parser.add_argument("--session", help="reuse a specific timestamp for this device")
    sub = parser.add_subparsers(dest="cmd", required=True)
    sub.add_parser("identify")
    uart_log.options(sub.add_parser("console"))
    run = sub.add_parser("bringup")
    uart_log.options(run, console=False)
    run.add_argument("--elf", type=Path, default=ROOT / "build/firmware/lunii-v3-bringup-ram.elf")
    run.add_argument("--yes", action="store_true", help="confirm the RAM load non-interactively")
    sub.add_parser("note").add_argument("text")
    sub.add_parser("report")
    args = parser.parse_args(argv)
    try:
        directory = session_dir(args)
        print(directory, flush=True)
        prefix = stamp()
        if args.cmd == "identify":
            return identify(directory, prefix)
        if args.cmd == "bringup":
            return bringup(args, directory, prefix)
        if args.cmd == "console":
            uart_log.record(args, directory / f"{prefix}-console.log")
        elif args.cmd == "note":
            with (directory / "notes.log").open("a") as out:
                print(f"[{uart_log.timestamp()}] {args.text}", file=out)
        else:
            report(directory)
        return 0
    except (OSError, EOFError, ValueError, termios.error) as error:
        print(error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
