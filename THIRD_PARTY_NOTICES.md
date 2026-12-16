# Third-party notices

OpenLunii's own code is licensed under GPL-3.0-only (see LICENSE). The
components below keep their own licenses. All of them are compatible with
distribution as part of a GPL-3.0 work (Apache-2.0 is GPL-3.0 compatible;
MIT, BSD-1-Clause, CC0-1.0 and public domain impose no conflicting terms).

Audit date: 2026-12-15. Exact revisions: `firmware/third_party/VERSIONS.md`,
fetched by `scripts/fetch-third-party.sh`.

## Compiled into the firmware or the simulator

| Component | Use | License | Upstream |
|---|---|---|---|
| CMSIS Device F7 (STMicroelectronics) | STM32F7 register definitions | Apache-2.0 | https://github.com/STMicroelectronics/cmsis_device_f7 |
| CMSIS Core (Arm) | Cortex-M7 core headers | Apache-2.0 | https://github.com/ARM-software/CMSIS_5 |
| jsmn (Serge Zaitsev) | JSON tokenizer (`metadata.json`, Audiobookshelf API) | MIT | https://github.com/zserge/jsmn |
| minimp3 (lieff) | MP3 decoder | CC0-1.0 | https://github.com/lieff/minimp3 |
| FatFs R0.16 (ChaN) | FAT/exFAT file system on the SD card | BSD-1-Clause (ChaN) | http://elm-chan.org/fsw/ff/ |
| font8x8 (Daniel Hepper, from Marcel Sondaar / IBM public domain VGA fonts) | 8×8 bitmap font | public domain | https://github.com/dhepper/font8x8 |

Their license texts are kept next to the sources in `firmware/third_party/<name>/`.
No transitive dependencies: none of these components pulls other code.

## Used at build or run time only (not redistributed)

| Component | Use | License |
|---|---|---|
| Arm GNU Toolchain 14.3.rel1 | cross compiler (downloaded by `make toolchain`) | GPL-3.0 with GCC runtime library exception; newlib (BSD-style) |
| SDL2 | graphical simulator (system library, dynamically linked) | zlib |
| FFmpeg | audiobook converter and demo card (external program) | LGPL-2.1+/GPL |
| CMake, Ninja, Python 3 standard library | build and tools | BSD-3-Clause, Apache-2.0, PSF |
| OpenOCD | SWD access on the bench (external program) | GPL-2.0 |
| pyserial (optional) | UART capture on the bench (`tools/bench/uart_log.py` falls back to a POSIX tty without it) | BSD-3-Clause |

The Python tools use only the Python standard library, except the optional pyserial.

## Test fixtures

`tests/fixtures/audio/*.mp3` (sine tones) and `tests/fixtures/sdcard/**/cover.bmp`
are generated for OpenLunii and covered by the project license.

## Not distributed

No Lunii firmware, bootloader, memory dump, decompiled code, device key,
serial number or Lunii content is part of this repository. Reverse
engineering notes in `docs/` describe hardware facts in our own words.
Trademarks belong to their owners; OpenLunii is not affiliated with Lunii.
