# V3 first power and RAM proof

Preparation record, 2026-12-16. No OpenLunii execution on hardware has
been demonstrated. This sequence ends at the first RAM proof and return
to the original system. The [extended checklist](bench-checklist.md) is for later diagnostics.

Keep the 3.1.5 unit offline. Do not start synchronization, connect the
storyteller's USB port, change SD contents, or accept an update, repair,
unlock or erase prompt. The probe has its own USB connection. Opening,
connecting the probe and interrupting the running MCU are separate from
observing USB. Only start a hardware session when the maintainer is ready
to perform it. The commands below have not been run on the target.

## Pack the bench

- One **STLINK-V3MINIE** with USB data cable for the Mac, keyed 1.27 mm
  STDC14 cable and a numbered STDC14 breakout. Use this table only with
  that probe's CN4 connector. An alternative probe needs its own pinout.
- At least five insulated jumpers with fine secure spring contacts or
  grabbers, strain relief, magnifier, nonconductive work surface, ESD
  protection, plastic opening tool and Torx T6 driver (DOC, [board
  notes](../hardware/lunii-v3/hardware.md)). Stop if the screw differs.
- Digital multimeter with DC volts, continuity, insulated fine tips and
  clips. Use COM and V/Ω sockets. Never place a current-range meter across
  a supply. No bench supply, SD programmer, soldering or extra serial
  adapter required for this plan. The probe includes a virtual COM port.
- Use the storyteller's own intact charged battery. Stop before opening
  if the enclosure is distorted or the battery is hot, leaking or swollen.
  Do not handle a damaged cell.
- On the Mac, install the [toolchain](toolchain.md), including Xcode CLT,
  Python 3, CMake, Ninja, FFmpeg for the host suites, OpenOCD 0.12 and
  the project's pinned ARM GNU toolchain. With the target disconnected,
  run each command in order from the repository root. Stop on any failure.

```sh
make toolchain
make test
make firmware
openocd --version
test -s build/firmware/lunii-v3-hello-ram.elf
test -s build/firmware/lunii-v3-hello-watch-ram.elf
```

Connect **only the probe** to the Mac. Compare `ls /dev/cu.*` before
and after connection and record the new virtual serial port locally.
Disconnect the probe. Do not guess among multiple serial adapters.

## Connection drawing and evidence

DOC, [ST UM2910, CN4 STDC14 table](https://www.st.com/resource/en/user_manual/dm00813040-.pdf#page=11)
and [STM32F730x8 DS12536, LQFP144 pin table](https://www.st.com/resource/en/datasheet/stm32f730z8.pdf#page=54).
EXP means measured on **v3-a only**, per the [board record](../hardware/lunii-v3/hardware.md).
This is a signal map. It does not establish a physical left-to-right
order on a different board or adapter.

```text
STLINK-V3MINIE CN4              Lunii V3 board                  Evidence
 5 or 7  GND       ───────────  GND                             verify locally
 3       T_VCC     <──────────  measured 3V3                    reference input
 4       T_SWDIO   <─────────>  SWDIO = J10 JTMS = PA13 (105)  EXP
 6       T_SWCLK   ──────────>  SWCLK = J10 JTCK = PA14 (109)  EXP
14       T_VCP_TX  <──────────  UART4 TX = PA0 (34)             pad INC
```

Leave all other wires disconnected, especially 11 (GNDDETECT), 12
(NRST) and 13 (probe output towards PA1). Pin 14 is a **probe input**.
PA1 (35) is unnecessary for hello. Do not connect any power output,
VBAT, USB 5 V or a ±RS-232 adapter. Do not use the probe's edge connector
numbering for CN4. Confirm pin 1 from markings and check cable continuity
to the numbered breakout with everything unplugged.

## Measure before wiring

1. Switch off. Remove all external cables. Follow the [opening guide,
   §2](first-hardware-steps.md) for fasteners and ribbon cables. Leave
   storage untouched. Disconnect the battery by its connector, never the
   wires. Stop if removal requires force or soldering.
2. Photograph the board and markings privately. Identify the MCU pin-1
   dot and check the package drawing before counting. Locate the labelled
   SWD header and separate GND, 3V3 and VBAT points. Confirm zero DC
   voltage on the rails before selecting continuity.
3. Touch the meter tips together to establish lead resistance. Check the
   intended ground against another marked ground. Check SWDIO and SWCLK
   against the J10 contacts in the drawing. Check for unintended bridges
   between adjacent contacts. A persistent near-short between ground and
   the supply, a shared signal or an ambiguous result means stop.
4. Only with magnification and stable probes, test a candidate UART pad
   against PA0. Avoid adjacent pins. Pins 31–33 are analog supply/reference
   pins. The ESP console near SW3 is a different interface. If the TX pad
   is uncertain, omit UART and follow the watch branch below after
   identification. Never substitute the screen.
5. Switch back to DC volts. With power absent, clip black to confirmed
   ground and red to the labelled 3V3 point. Insulate exposed metal.
   Reconnect the battery, switch on and record the stable rail near 3.3 V.
   Stop on an unexpected voltage, instability, heat or smell. Switch off,
   disconnect the battery, verify zero volts and remove the clips.
6. Connect the unpowered breakout per the drawing, ground first. Verify
   the breakout end of each wire against the named board pad. Secure the
   assembly. Reconnect the battery, power the board normally and connect
   the probe USB. Never move individual contacts with power applied.

## Identification and execution gates

1. Run `make bench-identify NAME=v3-a`. Inspect the new private
   `bench-results/v3-a/<timestamp>/` identity record and probe log.
   [Probe implementation](../../tools/bench/lunii_probe.py) and
   [ADR 0013](../decisions/0013-v3-development-target-ram-only.md)
   require DEV_ID 0x452, readable FLASH_OPTCR, RDP 1, and 64 KiB flash
   when readable. Any refusal ends the session. A family ID and RDP
   level alone cannot establish the board revision. QSPI register settings
   describe the controller configuration, not measured chip capacity.
2. If `iwdg_hw` is true, stop before RAM execution. The probe reports
   this as a note. Hello does not refresh a hardware watchdog. Repeated
   resets or an apparently successful connection followed by failure
   also require stopping. Never change option bytes to make a test pass.
   Without a known PA0 pad, skip steps 3–5 and see the watch branch.
3. If PA0 has been confirmed, run `make bench-console NAME=v3-a` with
   one serial adapter present. For multiple ports use
   `python3 tools/bench/session.py --name v3-a console --port PORT`
   with the recorded path. Expect 115200 8N1 (DOC-D, V3 loader UART
   initialization and [GPIO matrix](../hardware/gpio-matrix.md)). An
   idle application can be silent. If no known traffic confirms the
   connection, record the uncertainty and stop the serial experiment.
4. Only after the preceding checks, with **pin 13 still disconnected**
   and only the intended serial adapter present, run
   `make bench-run NAME=v3-a FW=hello`. Read the verification result.
   Type `v3:v3-a` only for this unit and this RAM image. The [session runner](../../tools/bench/session.py) listens without
   sending commands for the standard hello ELF filename. Keep that name.
   The disconnected output also prevents accidental host transmission.
5. Expect a hello banner and at least three increasing ticks roughly one
   second apart. No replies, GPIO profile or screen output are expected.
   The ability to halt cleanly at reset under RDP 1 is HYP. A loader
   exit code, a static display or an isolated banner does not prove a
   sustained run. Stop on timeout, a reset loop, fault or unexpected output.
6. Run `make bench-report NAME=v3-a`. Keep raw logs and photos private.
   Record only date, device alias, build revision, rail measurement, gates
   passed, tick count and time span, and return-to-stock result in a
   redacted summary. No serials, UID, network data or raw banners in Git.

### Watch branch when UART is unavailable

The [watch build](hello-ram.md) exposes `ol_hello_seconds` in SRAM and
does not drive GPIO. A verified debugger session must use the matching
ELF, apply the same SRAM range, identity, watchdog and approval gates,
and compare the symbol at two points separated by at least three seconds
of running time. Expect about three increments for three running seconds.
The host provides the display. This is **compiled only**. The UART session refuses the watch ELF and the [loader](../../tools/firmware-flash/run-in-ram.sh)
detaches GDB. Those two tools alone do not provide a watch window.
Until a guarded sampling session is available, end at identification
and perform step 6 and the recovery checks below.

## Board variants and recovery

For a later, separately approved bring-up, compare component markings
with PD3 and PD4 sampled under both pulls. DOC-D, 3.1.2 main routines
0x9001959E and 0x9001B33E, [profiles](../../firmware/boards/lunii-v3/ol_v3_profile.c)
and [compatibility matrix](../hardware/lunii-v3/compatibility.md).
PD3 low/high suggests PAM8019/MAX9792. PD4 low/high suggests
MCP73833/BQ25170. A changing value or discrepancy means unknown.
PD1:PD0 and optional ADC3_IN12/PC2 have no confirmed mapping to the
printed revision or SD metadata. Keep the profile at `none` for the
first session. Hello does not select a profile. No amplifier, charger
or backlight drive is part of this test. PE9 PWM is present in the
archived main image (DOC-D, 0x9001C1D4 and 0x9001C22A), but its safe
electrical envelope on this board is INC.

After success or failure, stop the host session. Disconnect the probe
USB, switch off, disconnect the battery and confirm zero voltage before
removing leads, ground last. Inspect for loose metal or damage. If safe,
restore the battery and case and start normally with no probe or USB.
Expect the original 3.1.5 system. If it does not return, disconnect
power safely, recheck connections unpowered and stop. No automated
restore is available. Preserve the log for diagnosis.

**Irreversible actions are outside this procedure.** Reducing RDP from
1 to 0 destroys internal flash including device-specific data. A signed
update or SD backup cannot restore it. See [backup limits](backup-restore.md)
and [ADR 0015](../decisions/0015-permanent-rules-and-phase-restrictions.md).
Neither an identification failure nor a missing tick authorizes an erase.
