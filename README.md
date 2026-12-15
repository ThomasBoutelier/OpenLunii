# OpenLunii

*[Français](README.fr.md)*

**The open-source audio platform for kids.** A free, community-driven,
modular firmware for **Lunii "Ma Fabrique à Histoires"** storytellers, in
the spirit of Rockbox: reuse the existing hardware, work offline, stay
simple for children, keep parents in control of content, no telemetry.

The first application is an audiobook player (local library, chapters,
exact resume after power-off, sleep timer). Podcasts, music, white noise
and [Audiobookshelf](https://www.audiobookshelf.org/) sync come next.

> **Status: nothing has run on a real Lunii yet.** The application logic
> is written and tested on the desktop; the V2 bring-up firmware builds
> but has not been tried on hardware. Milestones, in order: (1) our code
> running in RAM on a Lunii V2, (2) playing an MP3 from its SD card,
> (3) an installable and restorable firmware without opening the device.
> See [ROADMAP.md](ROADMAP.md).

OpenLunii is an independent project, **not affiliated with Lunii**. It
does not redistribute any Lunii firmware, content or proprietary code, and
does not reproduce Lunii's interactive story format or online services.

## Quick start (no hardware needed)

```sh
make toolchain   # local ARM toolchain in .toolchain/ (once)
make test        # C tests (ASan/UBSan) + Python tests
make firmware    # STM32 firmware images (build/firmware/)
make sim         # terminal simulator on a sample SD card
make demo-sd && make sim-gui SD=build/demo-sd   # SDL2 simulator with sound
```

Host requirements: CMake ≥ 3.20, Ninja, a C11 compiler, Python 3,
SDL2 (graphical simulator), FFmpeg (audiobook converter, demo card).

Import an audiobook to an SD card (or a directory):

```sh
tools/audiobook-converter/ol_convert.py my-book.m4b --sd /Volumes/SDCARD
```

## Repository layout

| Directory | Content |
|---|---|
| `firmware/app/` | portable application code: system core, apps, services (audio, player, graphics, input, persistence, networking) |
| `firmware/hal/` | ports (interfaces) to the hardware |
| `firmware/bsp/`, `firmware/boards/` | STM32F7 startup, clocks, UART, GPIO; board pinouts and bring-up firmware |
| `firmware/third_party/` | pinned dependencies (see THIRD_PARTY_NOTICES.md) |
| `simulator/` | terminal and SDL2 simulators, desktop implementations of the ports |
| `tools/` | audiobook converter, read-only backup, firmware image checks, bench tools |
| `tests/` | unit and integration tests, fixtures |
| `docs/` | hardware, architecture, decisions (ADR), procedures |

## Documentation

- [AGENTS.md](AGENTS.md) — project context, conventions, **safety rules**
- [Architecture](docs/architecture/overview.md) and [decisions (ADR)](docs/decisions/README.md)
- [Hardware](docs/hardware/README.md) — V2 and V3, GPIO, memory map
- [First hardware steps](docs/development/first-hardware-steps.md) (French)
- [Backup and restore](docs/development/backup-restore.md)

## Hardware safety

No script in this repository erases or programs flash memory or changes
device protections. The only hardware operations provided are **reading**
(backup) and **running code in RAM**. Always make a verified backup first.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) and [SECURITY.md](SECURITY.md).
Contributions without hardware are welcome: the simulator runs the same
application code as the firmware.

## License

OpenLunii code: **GPL-3.0-only** ([LICENSE](LICENSE)). Third-party
components keep their own licenses: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
