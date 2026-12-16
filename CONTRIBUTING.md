# Contributing to OpenLunii

Thank you for helping! OpenLunii is a community project: you do **not**
need a Lunii to contribute — the simulator runs the same application code
as the firmware.

## Before you start

1. Read [AGENTS.md](AGENTS.md): vision, architecture, conventions and the
   **hardware safety rules**. They apply to humans and AI assistants alike.
2. Look at [ROADMAP.md](ROADMAP.md). Hardware milestones come first; new
   apps or features must not delay them.
3. For structural changes, open an issue first; significant decisions get
   an ADR in `docs/decisions/`.

The V3 is the only actively developed hardware target
([ADR 0014](docs/decisions/0014-v3-only-active-target.md)). V2 work is
preserved at tag `v2-final` and in [legacy docs](docs/hardware/legacy/README.md);
the V1 is outside the goals. No OpenLunii firmware has run on a device yet.
See the [V3 compatibility matrix](docs/hardware/lunii-v3/compatibility.md)
for validation evidence and [installation research](docs/installation/README.md)
for the fully software installation goal; no method is known today.

## Development

```sh
make test        # must be green (C under ASan/UBSan, Python tools)
make firmware    # must build without warnings (-Werror)
make sim-gui SD=build/demo-sd
```

Rules (details in AGENTS.md):

- English for code, comments and technical docs; French user guides welcome.
- Every new source file starts with `SPDX-License-Identifier: GPL-3.0-only`.
- C11, `ol_`/`OL_` prefixes, **no dynamic allocation** in `firmware/app/`.
- Every new module in `firmware/app/` comes with unit tests.
- Atomic commits, imperative message prefixed by area
  (`app:`, `firmware:`, `docs:`, `tools:`, `build:`).

Choose the V3 hardware profile explicitly with CMake’s `-DOL_V3_PROFILE=<name>`;
the default is `none` (images build, nothing revision-dependent is driven). See the
[toolchain guide](docs/development/toolchain.md) for the configure command.
PD3/PD4 straps check this choice; automatic detection is disabled until
experimental validation. Audio diagnostics refuse to drive the amplifier
on a profile/strap mismatch. Never bypass these guards.

## Hardware facts

Every hardware fact must cite its source and status (DOC, DOC-D, EXP, HYP,
INC — see [hardware statuses](docs/hardware/README.md)). Never present a hypothesis as a fact.
A driver that was only compiled or simulated is **not** "working".

## What must never be committed

Lunii firmware or bootloader images, memory dumps, backups, decompiled
code, device serial numbers, keys, Wi-Fi credentials, Lunii content. If
you work on reverse engineering, describe what the hardware does in your
own words and cite addresses; never paste decompiled code.

## Hardware operations

Contributions must never add automatic flash writes, erases, option-byte
or RDP changes. Tools that touch a device must be read-only or run in RAM,
and must refuse unknown hardware. The bench and loader require RDP 1 and
use V3 policy exclusively; no target selector is needed. Confirm RAM loads
with `v3:<device name>`. There is no V3 backup tool. `tools/bench/test_bench_safety.py`
enforces this; do not weaken it.

## License

By contributing you agree that your contribution is licensed under
GPL-3.0-only. Sign-off is not required.
