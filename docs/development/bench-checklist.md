# V3 extended bench checklist

For the first RAM proof, use the [receive-only hello procedure](v3-bench-readiness.md).
Stop there until the original system has been restored by a normal power cycle.
This checklist covers a later bring-up session with separately verified wiring.
Full step-by-step procedure with expected results and stop conditions (French):
[first-session.md](first-session.md). The V3 is the only active target
([ADR 0014](../decisions/0014-v3-only-active-target.md)). No OpenLunii
firmware has run on a device yet; these checks describe expected results.

- [ ] Build with `make firmware`. Use one device name throughout, such as `v3-a`. Select the hardware profile explicitly with CMake’s `-DOL_V3_PROFILE=<name>` ([configure command](toolchain.md)); the default `none` drives nothing revision-dependent (the amplifier diagnostics refuse to run); pick the profile suggested by the bring-up `profile:` line.
- [ ] Switch off the storyteller, disconnect USB and **disconnect the battery** for continuity measurements and soldering. Identify the pads using the [wiring guide](first-hardware-steps.md). Pin assignments and PD3/PD4 meanings are documentary evidence (DOC/DOC-D); confirm them on this board.
- [ ] With power off, connect GND, SWDIO to PA13 and SWCLK to PA14. On STLINK-V3MINIE connect **T_VCC to measured board 3V3, never VBAT or USB 5 V**; it is a reference input. Leave NRST disconnected. For a separate 3.3 V UART adapter connect GND, RX to PA0 and TX to PA1 only after identifying the pads; leave power outputs disconnected. Follow the wiring guide for STLINK VCP naming. Reconnect the battery and power the board from its battery or USB, never from probe power outputs. Stop on heat, smell or abnormal voltage.
- [ ] Run `make bench-identify NAME=v3-a`. Require DEV_ID 0x452, readable FLASH_OPTCR and **RDP 1** (RDP byte other than 0xaa/0xcc). Flash size may be unreadable; if readable it must be 64 KiB. Stop on refusal, RDP 0 or RDP 2. Never change RDP or option bytes or write/erase flash. QSPI is informational; there is no V3 backup tool.
- [ ] If UART4 is located, run `make bench-console NAME=v3-a` for a 30-second baseline and power-cycle during capture. For several adapters, select the tty with `python3 tools/bench/session.py --name v3-a console --port /dev/ttyUSB0`. Use `--autobaud` with repeated traffic if text is garbled. UART4 is still unlocated on `v3-a`.
- [ ] With UART available, run `python3 tools/bench/session.py --name v3-a bringup --seconds 60`. Type **`v3:v3-a`** when prompted. The loader checks the RAM ELF and identifies the board again. Capture the banner, replies to `s` and `v`, and the `profile:` line (selected profile, PD3/PD4, stability, automatic detection disabled). If UART is unavailable, stop after identification. PE9 drive limits remain unvalidated. `reset halt` under RDP 1 remains unvalidated (HYP, ADR 0013).
- [ ] Before audio/MP3, check the profile line. `diag-audio` and `diag-mp3` refuse amplifier drive on a profile/strap mismatch, unstable straps or an unsupported amplifier sequence (MAX9792). Stop on refusal. Straps check the build-time choice; automatic detection is disabled pending experimental validation.
- [ ] During capture, press one button or move the wheel one step at a time. Record actions in a second terminal, e.g. `python3 tools/bench/session.py --name v3-a note "Pressed OK once"`.
- [ ] Run `make bench-report NAME=v3-a`. Compare action times, console lines and `gpio.csv` before assigning pins. Power-cycle and verify the original firmware resumes, then switch off and disconnect USB before removing leads. Record validation with date, device and log in the ROADMAP and [V3 compatibility matrix](../hardware/lunii-v3/compatibility.md) only after actual observation.

Each `identify` starts a timestamped directory under `bench-results/<device>/`.
Other commands use the latest session for that device. Pass `--session TIMESTAMP`
before the subcommand to select an earlier one. Keep logs local because the UART
banner includes the device UID. See [backup limitations](backup-restore.md).
