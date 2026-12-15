# First V2 bench session

Full step-by-step procedure with expected results and stop conditions (French): [first-session.md](first-session.md).

- [ ] Build the RAM image with `make firmware`. Pick a device name such as `v2-a`. Use the same name throughout.
- [ ] Switch off the storyteller and disconnect USB. Identify the pads by continuity as described in the [wiring guide](first-hardware-steps.md). The V2 pin assignments are documentary evidence (DOC-D). Confirm the pads on this board before connecting.
- [ ] Connect probe GND to board GND, SWDIO to PA13 and SWCLK to PA14. Connect a **3.3 V logic** UART adapter’s GND to GND, RX to PA0 and TX to PA1. Leave adapter power outputs disconnected. Power the storyteller from its battery and wake it to the home screen.
- [ ] Run `make bench-identify NAME=v2-a`. Check the saved verdict, DEV_ID (0x452), flash size (64 KiB) and RDP (0xAA). Stop on refusal. An unmapped QSPI cannot be read as a backup.
- [ ] Run `make bench-console NAME=v2-a` for a 30-second baseline. Power-cycle the storyteller during capture to observe boot messages. For several adapters, select the tty with `python3 tools/bench/session.py --name v2-a console --port /dev/ttyUSB0`. Use `--autobaud` with repeated UART traffic if the text is garbled.
- [ ] At the home screen, run `python3 tools/bench/session.py --name v2-a bringup --seconds 60`. Type the device name when prompted. The loader checks the RAM ELF and identifies the board again. Capture includes the startup banner and the replies to `s` and `v`.
- [ ] During capture, press one button or move the wheel one step at a time. In a second terminal record each action with e.g. `python3 tools/bench/session.py --name v2-a note "Pressed OK once"`.
- [ ] Run `make bench-report NAME=v2-a`. Compare the action times, console lines and `gpio.csv` in the printed session directory before assigning any pin. Power-cycle to restart the original firmware, then switch off before disconnecting leads.

Each `identify` starts a timestamped directory under `bench-results/<device>/`. Other commands use the latest session for that device. Pass `--session TIMESTAMP` before the subcommand to select an earlier one. Keep logs local because the UART banner includes the device UID. The RAM session does not create a backup.
