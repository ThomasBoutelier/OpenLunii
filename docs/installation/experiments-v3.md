# Experiments on a real Lunii V3 (installation feasibility)

Part of the [feasibility study](feasibility-study.md). Every experiment
here is non-destructive. Raw outputs stay on the maintainer's machine under
`bench-results/` (ignored by Git); only anonymised results are written
here: no serial number, no volume UUID, no story identifiers, no key.

Host: macOS 26 (Darwin 25.6), Apple Silicon, libusb 1.0.30 (Homebrew).
Device: **`v3-a`**, the maintainer's V3 (the unit whose SWD pads were
measured, docs/hardware/lunii-v3/hardware.md), firmware 3.1.5. It has a
faulty volume knob and is due for replacement: the maintainer declared it
**fully expendable** (2026-12-16): writing or deleting anything on its
storage is allowed (stories are backed up elsewhere), a brick is
acceptable. The permanent project rules apply (ADR 0015): no exploit, no
bypass of signature or encryption, no search for the manufacturer's keys,
nothing secret or identifying published or committed (local identification
of `v3-a` is fine), irreversible operations only with the maintainer's
consent.

Tool: `tools/diagnostics/lunii_observe.py` (read-only; see its docstring).

## X1 — USB identity, configurations, interfaces, endpoints (2026-12-16)

- **Hypothesis**: over USB, the V3 exposes only a mass-storage interface;
  no DFU, serial (CDC), HID or vendor interface that could be a
  programming or maintenance channel.
- **Method**: read what macOS already holds, without opening the device
  handle and without any USB request: IORegistry, and the cached
  descriptors through libusb (`libusb_get_device_descriptor`,
  `libusb_get_config_descriptor`; no `libusb_open`, no transfer).
- **Commands**: `lunii_observe.py usb`, `lunii_observe.py locate`
  (IORegistry: `ioreg -a -r -c IOUSBHostDevice -l`).
- **Result** (serial number redacted at the source):

  | Field | Value |
  |---|---|
  | VID:PID | 0483:A341 ("STMicroelectronics" / "Lunii") |
  | bcdUSB / bcdDevice | 0x0201 / 0x0200 |
  | Device class | 0 (per interface), EP0 64 bytes |
  | Speed | 480 Mb/s (high speed) |
  | Configurations | 1: wTotalLength 32, bmAttributes 0xC0 (self-powered, no remote wake-up), MaxPower 100 mA |
  | Interfaces | 1: #0 alt 0, class 0x08 mass storage, subclass 0x06 SCSI transparent, protocol 0x50 Bulk-Only, string "Lunii Interface" |
  | Endpoints | 0x81 bulk IN 512 B, 0x01 bulk OUT 512 B |
  | SCSI INQUIRY (as seen by macOS) | vendor "STM", product "Product", revision "0.01"; one LUN; no VPD pages |
  | Media | 8 054 112 256 bytes, MBR, one FAT32 partition "LUNII" (7 944 011 776 bytes, offset 4 MiB) |

  wTotalLength 32 = 9 (configuration) + 9 (interface) + 2 × 7 (endpoints):
  there is no room for any other interface, alternate setting or
  class-specific descriptor.
- **Conclusions**: H1 confirmed (EXP). No DFU runtime interface, so no
  "detach to DFU" path in normal mode. The identity strings and endpoint
  layout are those of ST's USB device library MSC example (HYP, strong).
- **New leads**: bcdUSB 2.01 implies a BOS descriptor (probably LPM only,
  HYP); reading it needs a GET_DESCRIPTOR request on an opened handle (not
  done; could be read harmlessly by Linux `lsusb -v`, which the kernel
  already fetched).
- **Limits**: normal mode only (device on, main firmware 3.1.5). The
  backup firmware, the bootloader and the switched-off state were not
  observed (X4–X6).

## X2 — Storage identity and read-only mount (2026-12-16)

- **Hypothesis**: the volume `/Volumes/LUNII` is the Lunii's (not another
  disk), and it is mounted read-only.
- **Method**: IORegistry chain from the 0483:A341 device to the IOMedia BSD
  names; `diskutil info`; `mount`.
- **Commands**: `lunii_observe.py locate`; `diskutil info disk<N>s1`;
  `mount`.
- **Result**: the whole disk and its partition are children of the
  0483:A341 device; mount flags `msdos, local, nodev, nosuid, read-only,
  noatime`.
- **Conclusions**: the observations below read the Lunii, read-only (EXP).
- **Limits**: the read-only mount was made by the maintainer before the
  session; how to keep macOS from mounting it writable at the next plug is
  handled in X4.

## X3 — Firmware version and storage inventory (2026-12-16)

- **Hypothesis**: the firmware version and the storage layout can be read
  without touching any secret, and the reading writes nothing.
- **Method**: `.md` read on two bounded ranges only (header 0x00–0x07,
  hardware version 0x38–0x3F; the serial number at 0x1A–0x31 and key
  material from 0x40 are never requested); inventory of names, sizes and
  dates; macOS block-storage write counter before and after.
- **Commands**: `lunii_observe.py storage /Volumes/LUNII`,
  `lunii_observe.py snapshot /Volumes/LUNII`.
- **Result**:
  - `.md`: V3 layout (md version 6), firmware **3.1.5**; hardware bytes
    0x38–0x3F = `01 00 00 00 10 00 00 00`, i.e. two **little-endian** u32
    (1, 0x10), which Lunii_v3.RE writes "v1.10" (byte order EXP, meaning
    HYP; identical to R2's example, so most likely a common value, not an
    identifier).
  - `version`: `2023-06-14 14:51 UTC`, the date of the SD image (identical
    to R2's example: a factory image date, not an identifier).
  - Root: `.md .pi .cfg .bgt .logo version uplugged etc/ .content/`
    (Lunii files, roles per R2); `wifi.prefs` absent (no Wi-Fi network
    stored on the storage); `etc/` empty.
  - Host artefacts: `.fseventsd`, `.Spotlight-V100`, `._.pi`,
    `._.pi.hidden`, `System Volume Information` (written by computers that
    mounted the volume writable earlier, dates in 2023 and 2025).
    `.Spotlight-V100` cannot be listed ("Operation not permitted"): a macOS
    privacy restriction, not a device limitation.
  - Third-party tool: `.pi.hidden` (Lunii.QT's list of hidden stories):
    Lunii.QT was used on this device before.
  - `.content/`: 91 story folders, 10 098 files, about 5.7 GB; each folder
    has `bt li ni nm rf ri sf si` as described by R2.
  - Write counter: 0 bytes / 0 operations before and after (two full
    inventories, about 1 min each).
- **Device read errors** (second run, tool v2): 7 folders under
  `.content` failed with `Input/output error`; listing them again a minute
  later succeeded. The macOS block-storage read-error counter for the
  device rose from 1 to 22 (0 write errors, 0 writes). These are errors of
  the device or the link (the SD card, the firmware's mass-storage
  service under sustained reads, or the cable), not of the tool: the first
  version of the tool skipped such errors silently, the current one records
  them and marks the inventory incomplete.
- **Conclusions**: H5, H6, H7 confirmed (EXP). The device runs a firmware
  newer than the ones analysed by R2 (3.1.2/3.1.3): R2's conclusions are
  plausible but not verified for 3.1.5.
- **Limits**: names and sizes only, contents never read (except the two
  `.md` ranges and the plain date in `version`). One unit; the read errors
  may come from this unit's age.

## X4–X7 — Unplug, switched-off, boot with USB, displayed version (2026-12-16)

- **Hypotheses**: (X4) the Lunii enters or leaves USB mode on cable plug /
  unplug while switched on; (X5) it enumerates while switched off; (X6) the
  bootloader enumerates during boot; (X7) the version shown matches `.md`.
- **Method**: the maintainer handles the device and notes times and
  screens; a watcher polls the IORegistry every 0.25 s for 0483:A341, its
  BSD disks and its mount state (timeline kept in `bench-results/`).
- **Results** (times: maintainer to the minute, watcher to 0.25 s):

  | Step | Maintainer | Watcher | Status |
  |---|---|---|---|
  | X4 unplug (device on, "USB" screen) | LED off; screen goes back to the first story | disk gone at 09:34:44 while the USB device stays; USB device gone at 09:35:02 | EXP |
  | X4 replug (device on, story screen) | nothing happens, story screen stays | no enumeration for 4 min | EXP |
  | X7 settings → About | version 3.1.5 | — | EXP (= `.md`) |
  | X5 switched off, cable plugged | charging LED on, device stays off | no enumeration | EXP |
  | X6 switch on with cable plugged | avatar screen, ~1 s story picture, then "USB" | device then disk at 09:39:11–12; nothing earlier | EXP |
  | X6 bis, same | on at 09:46:25 | device at 09:46:39 (≈ 14 s) | EXP |

- **Conclusions**:
  - USB mass-storage mode is entered **only at boot with the cable
    plugged**: not on hot-plug while running (X4), not while switched off
    (X5, charging only). EXP.
  - Nothing enumerates before the main firmware's "USB" screen: the
    bootloader does not appear on USB (EXP within the watcher's
    resolution; consistent with R2's bootloader logs, which show no USB
    initialisation).
  - The disk disappearing 18 s before the USB device at X4 suggests that
    leaving the "USB" screen (a button press, not remembered by the
    maintainer) ends USB mode by removing the medium first (HYP).
  - The `.md` version string matches the version displayed (3.1.5).
- **Limits**: human timing for the actions; the backup firmware mode is
  still not observed.

## X8 — Device read errors and USB resets (2026-12-16)

### Repeat after restarting macOS (2026-12-16)

- **Question** — Does normal USB enumeration after a host restart imply
  reliable filesystem reads? No on this run. No controlled cable change.
- **Method** — In the host environment, `lunii_observe.py` found one
  0483:A341 device among 11 visible USB devices. The sandbox alone could
  not query IORegistry. The matching partition was initially unmounted.
  Requested a read-only mount, verified the OS read-only flag and device
  identity, then ran the inventory. No synchronization or update requested.
- **EXP** — One configuration, interface 0 alternate 0, class/subclass/
  protocol 08/06/50. Bulk endpoints 0x81 and 0x01, 512 bytes each. The
  following IOBlockStorageDriver counters bracket mount, observation
  and normal unmount. They include any concurrent host traffic.

  | Counter | Before | After | Change |
  |---|---:|---:|---:|
  | Read operations | 2,077 | 2,740 | +663 |
  | Bytes read | 9,865,307 | 13,837,494 | +3,972,187 |
  | Read errors | 7 | 14 | +7 |
  | Write operations | 137 | 137 | 0 |
  | Bytes written | 760,320 | 760,320 | 0 |
  | Write errors | 0 | 0 | 0 |

- **Stop** — Interrupted the directory walk when repeated read errors
  accompanied long stalls. Normal unmount succeeded. No complete snapshot,
  version reading or file comparison from this run. The initial writes
  predate the measurement interval and their cause is unknown.
- **Limits** — The counter delta identifies a failure on the storage path.
  It cannot identify a faulty component, a USB reset or a specific file.
  A host reboot did not suffice to obtain a complete inventory. Do not
  repeat full scans on this connection. Compare another known-good data
  cable on the same port with read-only mounting and stop at the first
  additional read error. Do not initiate synchronization or factory reset.

### Original observation

- **Observation**: after X6, mounting failed repeatedly ("Unable to read
  directory (Input/output error)"); each failure came with read errors at
  the block layer and a USB reset by macOS (device re-enumerated, same
  identity). Later, after a power cycle, macOS mounted the volume
  read-only by itself after a failed repair attempt ("macOS can't repair
  the disk"), and a full inventory completed (10 111 files) while the
  device reset twice during it. Write counter: 0 throughout.
- **Raw read test** (root, read-only `O_RDONLY` on the whole disk, run by
  the maintainer): the first 2 MiB read fine, then the device stopped
  answering at byte 2 097 152 (before the partition, which starts at
  4 MiB); mount attempts failed after 4 to 13 MB. The failure point moves;
  every file read eventually succeeds after retries.
- **Interpretation**: not fixed bad sectors (HYP strong); an unstable link
  or a device that stalls under sustained reads. Candidates: the USB hub
  and dock the Lunii was plugged into, the cable, the ageing SD card, or
  the firmware's mass-storage service. Next: direct port, other cable;
  then another SD card.
- **Side observations**: macOS showed "Allow accessory to connect?" after
  the resets; until answered, the device stays enumerated without
  interfaces (EXP). The first inventory of the morning, made with the first
  version of the tool, had silently skipped 923 files of 8 story folders
  because of these errors; nothing had changed on the device (newest date
  among them: March 2026).
- **Tool defects** (scratch scripts, fixed): the raw scan took the disk size
  from `lseek(SEEK_END)`, which returns 0 on a macOS raw disk (nothing was
  read); after a device reset it kept retrying every sector on an invalid
  descriptor (ENXIO) instead of stopping at the first error.

## Tool defects found on the real device (and fixed)

| Defect | Cause | Fix |
|---|---|---|
| I/O errors skipped silently, inventory looked complete | `os.walk` without `onerror` | errors recorded, inventory marked incomplete, `diff` refuses incomplete snapshots |
| `locate` listed the single interface 3 times | macOS driver nubs repeat `bInterfaceClass` | only `IOUSBHostInterface` objects counted (regression test with nubs) |
| `usb` showed an empty name for the Lunii | libusb path reads no string (by design) | names taken from the IORegistry (serial never taken) |
| hardware version decoded as 16777216.268435456 | big-endian assumed from R2's text | little-endian, as observed (test fixture updated) |
| firmware version decoded digit by digit (bytes 2, 4, 6) | Lunii.QT's reading | NUL-terminated string at 0x02..0x19 (`06 00 "3.1.5" 00` observed), digit reading kept as fallback |
| `.Spotlight-V100` (refused by macOS) made the inventory "incomplete" | host permission treated as device error | noted as skipped host artefact; device errors still mark it incomplete |
| `.pi.hidden` reported as unknown | not a Lunii file | classified as "third-party tool (Lunii.QT)" |

## Next experiments

They need the maintainer. Writes to the storage are allowed on `v3-a`;
observations are still taken on a read-only mount so that before/after
differences come from the device, not from macOS.

| # | Question | What the maintainer does | What the tool records |
|---|---|---|---|
| X9 | Are the read errors caused by the hub, the cable, the SD card or the firmware? | plug directly into the Mac, other cable, boot with USB; later another SD card | resets and read errors during a full inventory |
| X10 | Official synchronisation / update | OK 3 s with Wi-Fi configured, or via the app | snapshot diff before/after (`fa.bin`, `.pi`, `.md` header) |
| X11 | Does the bootloader still reject an unsigned `fa.bin`, and what does it do with it? (conformance check of the documented behaviour, not a bypass attempt) | we copy a file of random bytes named `fa.bin`; the maintainer restarts the Lunii with USB plugged | boots or not, file kept or deleted, timeline |
| X12 | What does the official factory reset erase on the storage? | factory reset from the mobile application | snapshot diff before/after |

Not planned: undocumented button combinations at boot, crafted update
files, Wi-Fi traffic capture, mobile app analysis.
