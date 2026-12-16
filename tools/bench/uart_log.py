# SPDX-License-Identifier: GPL-3.0-only
"""Capture timestamped UART lines using pyserial or a POSIX tty."""
import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
from glob import glob
import math
import os
from pathlib import Path
import select
import sys
import termios
import time
import tty

try:
    import serial
except ImportError:
    serial = None

RATES = (115200, 9600, 57600, 230400, 460800, 921600)
PATTERNS = ("/dev/tty.usbmodem*", "/dev/tty.usbserial*", "/dev/tty.SLAB*", "/dev/ttyUSB*")


def timestamp():
    return datetime.now(timezone.utc).isoformat(timespec="milliseconds")


def select_port(port):
    if port:
        return port
    ports = sorted(p for pattern in PATTERNS for p in glob(pattern))
    if len(ports) != 1:
        raise ValueError("Select --port explicitly. Detected: " + (", ".join(ports) or "none"))
    return ports[0]


def score(sample):
    text = sample.decode("utf-8", errors="replace")
    if not text.strip():
        return 0.0
    return sum(c != "\ufffd" and (c.isprintable() or c in "\t\r\n") for c in text) / len(text)


@contextmanager
def connection(port, baud):
    if serial is not None:
        with serial.Serial(port, baud, timeout=0, write_timeout=1) as stream:
            yield stream.fileno()
        return
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        original = termios.tcgetattr(fd)
        try:
            tty.setraw(fd)
            attrs = termios.tcgetattr(fd)
            attrs[2] |= termios.CLOCAL | termios.CREAD
            attrs[2] &= ~(termios.CSTOPB | getattr(termios, "CRTSCTS", 0))
            speed = getattr(termios, "B" + str(baud), None)
            if speed is None and sys.platform != "darwin":
                raise ValueError(f"Unsupported POSIX rate: {baud}")
            attrs[4] = attrs[5] = baud if speed is None else speed
            termios.tcsetattr(fd, termios.TCSANOW, attrs)
            termios.tcflush(fd, termios.TCIFLUSH)
            yield fd
        finally:
            termios.tcsetattr(fd, termios.TCSANOW, original)
    finally:
        os.close(fd)


def read_chunk(fd, timeout):
    if not select.select([fd], [], [], max(0, timeout))[0]:
        return b""
    chunk = os.read(fd, 4096)
    if not chunk:
        raise OSError("UART disconnected")
    return chunk


def autobaud(port):
    best, quality = None, 0
    for rate in RATES:
        try:
            with connection(port, rate) as fd:
                sample = bytearray()
                end = time.monotonic() + 1
                while time.monotonic() < end and len(sample) < 4096:
                    sample.extend(read_chunk(fd, end - time.monotonic()))
        except (ValueError, termios.error):
            continue
        result = score(sample)
        if result > quality:
            best, quality = rate, result
    if best is None:
        raise ValueError("No readable sample. Generate UART traffic or select --baud.")
    return best


class Lines:
    def __init__(self, output):
        self.output = output
        self.pending = bytearray()
        self.after_cr = False

    def emit(self):
        print(f"[{timestamp()}] {self.pending.decode('utf-8', errors='replace')}",
              file=self.output, flush=True)
        self.pending.clear()

    def feed(self, chunk):
        for byte in chunk:
            if byte in (10, 13):
                if byte == 13 or not self.after_cr:
                    self.emit()
            else:
                self.pending.append(byte)
            self.after_cr = byte == 13


def capture(fd, output, seconds, commands=()):
    lines = Lines(output)
    start = time.monotonic()
    end = start + seconds
    commands = iter(commands)
    command = next(commands, None)
    due = start
    try:
        while time.monotonic() < end:
            if command is not None and time.monotonic() >= due:
                if os.write(fd, command.encode("ascii")) != len(command):
                    raise OSError("Incomplete UART command")
                command = next(commands, None)
                due = time.monotonic() + min(0.5, seconds / 3)
            deadline = min(end, due) if command is not None else end
            lines.feed(read_chunk(fd, deadline - time.monotonic()))
    finally:
        if lines.pending:
            lines.emit()


def duration(value):
    seconds = float(value)
    if not math.isfinite(seconds) or seconds <= 0:
        raise argparse.ArgumentTypeError("duration must be finite and positive")
    return seconds


def options(parser, console=True):
    parser.add_argument("--port", help="UART tty (default: detect a single adapter)")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--baud", type=int, default=115200)
    if console:
        group.add_argument("--autobaud", action="store_true")
        parser.add_argument("--send", choices=list("svudnh"), action="append", default=[])
    parser.add_argument("--seconds", type=duration, default=30)


def record(args, output):
    port = select_port(args.port)
    baud = autobaud(port) if args.autobaud else args.baud
    print(f"Capturing {port} at {baud} baud", file=sys.stderr)
    with output.open("x", encoding="utf-8") as log, connection(port, baud) as fd:
        capture(fd, log, args.seconds, args.send)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    options(parser)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    try:
        record(args, args.output)
    except (OSError, ValueError, termios.error) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
