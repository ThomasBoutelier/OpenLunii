# Legacy hardware targets (V2, V1)

Since [ADR 0014](../../decisions/0014-v3-only-active-target.md) the V3 is
the only actively developed target. This folder keeps what we learned about
older models. Nothing here is built, tested or maintained on `main`.

| Model | Content | Last code |
|---|---|---|
| [V2](lunii-v2/hardware.md) | hardware facts (DOC-D from firmware 2.22), unknowns; bootloader analysis in [../../reverse-engineering/v2-bootloader.md](../../reverse-engineering/v2-bootloader.md) | tag `v2-final` |
| [V1](lunii-v1/README.md) | one board observed (chip-on-board MCU, parallel screen) | none |

No V2 code has ever run on a device: every V2 driver and tool stayed
"compiled only".

## Reviving the V2 (for a future contributor)

You need a real V2 (STM32F730, RDP 0, `fa.bin` checked by CRC-32) and the
bench described in [first-session.md](../../development/first-session.md).

1. Read AGENTS.md and ADR 0002, 0008, 0012 and 0014. Open an issue or an
   ADR proposal: re-adding a target is a structural decision.
2. Inspect the last V2 state without touching `main`:
   `git switch --detach v2-final`. It contains:
   - `firmware/boards/lunii-v2/` (board, bring-up, diagnostics);
   - `firmware/linker/stm32f730_qspi_v2*.ld`, `firmware/budget/lunii-v2*.json`
     (QSPI `fa.bin` and dual-boot layouts);
   - `tools/firmware-flash/lunii_fw_v2.py` (bootloader CRC model) and its tests;
   - `tools/firmware-backup/` (read-only SWD backup, RDP 0 only) and the
     backup tests in `tools/bench/test_bench_safety.py`;
   - the V2 target (`--target v2`) of `tools/bench/lunii_probe.py`.
3. Do **not** restore it as a second copy of the board code. Add a profile
   next to the V3 ones instead: the drivers in `firmware/drivers/stm32f7/`
   and all of `firmware/app/` are shared; the V2 differences (USB on PA10
   active low, digital jack on PA7, NFC on I2C3, revision on PD0..PD3,
   PAM8019 only) fit the profile model of `firmware/boards/lunii-v3/ol_v3_profile.h`
   (generalise it to a per-board profile if needed).
4. Bring back the V2 tools together with their tests, unchanged
   (`git checkout v2-final -- <paths>`), and keep every safety assertion.
5. Validate on the device in RAM first (milestone 1), record the evidence
   in the ROADMAP and the compatibility matrix, then only consider the
   QSPI path (ADR 0008/0012), which writes to the device.
