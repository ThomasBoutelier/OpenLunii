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
> is tested on the desktop; V3 firmware builds, but no hardware support
> is announced as working without experimental validation. The **V3 is
> the priority and only actively developed target** ([ADR 0014](docs/decisions/0014-v3-only-active-target.md)).
> Milestones, in order: (1) our code running in RAM on a V3,
> (2) playing an MP3 from its SD card, (3) a non-invasive, fully software
> installation accessible to non-experts, if technically possible.
> This installation is a major goal, but **no method is known today**:
> the V3 main firmware is ECDSA-signed and the MCU uses RDP 1
> (DOC, [V3 hardware](docs/hardware/lunii-v3/hardware.md)). See the
> [compatibility matrix](docs/hardware/lunii-v3/compatibility.md),
> [installation research](docs/installation/README.md) and [ROADMAP.md](ROADMAP.md).

The V2 is a historical target: its work is preserved at tag `v2-final`
and in [legacy hardware documentation](docs/hardware/legacy/README.md).
The V1 is outside the project goals.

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
| `tools/` | audiobook converter, RAM loader, bench tools |
| `tests/` | unit and integration tests, fixtures |
| `docs/` | hardware, architecture, decisions (ADR), procedures |

## Documentation

- [AGENTS.md](AGENTS.md) — project context, conventions, **safety rules**
- [Architecture](docs/architecture/overview.md) and [decisions (ADR)](docs/decisions/README.md)
- [Hardware](docs/hardware/README.md) — active V3, legacy targets, GPIO, memory map
- [First hardware steps](docs/development/first-hardware-steps.md) (French)
- [Backup and restore](docs/development/backup-restore.md)

## Hardware safety

No script in this repository erases or programs flash memory or changes
device protections. The bench and loader require **RDP 1** and allow
read-only identification and **running code in RAM**. There is no V3 backup
tool: internal flash is unreadable under RDP 1. Never change RDP or option
bytes or write flash during a bench session. See the
[backup limitations](docs/development/backup-restore.md) and
[first-session procedure](docs/development/first-session.md).

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) and [SECURITY.md](SECURITY.md).
Contributions without hardware are welcome: the simulator runs the same
application code as the firmware.

## License

OpenLunii code: **GPL-3.0-only** ([LICENSE](LICENSE)). Third-party
components keep their own licenses: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
