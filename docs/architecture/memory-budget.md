# Lunii V2 memory budget

`make firmware` links `build/firmware/lunii-v2-app-sizecheck.elf` for measurement only.
Never load this ELF. It includes the BSP, the complete portable app archive, the
renderer and fonts, minimp3, the networking client, and inert application ports.
The build emits an ELF, GNU link map and stack report for this target. The
existing RAM bring-up remains the hardware milestone.

## Measured cross-build

ARM GNU 14.3.rel1, Cortex-M7 hard-float, MinSizeRel (`-Os`). All figures are bytes.
A region's usage extends from its origin through its last occupied byte, including
alignment and gaps. QSPI includes the vector/header gap and the initial values
copied into DTCM. RAM includes zero-initialized storage and both stack reserves.
The caps in [the board budget](../../firmware/budget/lunii-v2.json) leave physical
space for integration and, in QSPI, the final CRC.

| Region | Origin | Capacity | Measured | Build cap | Available before cap |
|---|---:|---:|---:|---:|---:|
| Main QSPI | 0x90000000 | 262,144 | 45,472 | 229,376 | 183,904 |
| DTCM | 0x20000000 | 65,536 | 56,512 | 61,440 | 4,928 |
| SRAM1 | 0x20010000 | 180,224 | 106,368 | 163,840 | 57,472 |
| SRAM2 | 0x2003C000 | 16,384 | 0 | 14,336 | 14,336 |

| QSPI contribution from application objects | Measured | Build cap | Available before cap |
|---|---:|---:|---:|
| App, library, UI, player, PCM and other core services | 7,852 | 10,240 | 2,388 |
| MP3 including minimp3 | 16,452 | 20,480 | 4,028 |
| Graphics, BMP, renderer and fonts | 5,121 | 7,168 | 2,047 |
| HTTP and Audiobookshelf | 11,637 | 14,336 | 2,699 |

The checker counts live archive input sections in file-backed ELF address
ranges. Initialized font tables contribute 1,792 bytes to graphics in QSPI and
also occupy DTCM. The region total additionally covers startup, BSP, stubs,
runtime libraries and linker padding. Future filesystem and hardware drivers
will add code. Component caps cover these archive objects only.

## Static storage and design estimates

- **Measured.** The app object occupies 52,188 bytes in SRAM1. Its library
  holds 64 summaries in 11,016 bytes including counters and padding. Its
  25,860-byte scan workspace includes the 16 KiB JSON input and a parsed book.
  The separate jsmn token array occupies 17,408 bytes in DTCM. A possible
  saving is to give parsing and playback a union of scratch buffers once their
  lifetimes are proved disjoint. The JSON input and tokens are live together
  during parsing. The current budget charges both.
- **Measured.** The decoder occupies 10,944 bytes plus a 4,608-byte stereo
  decode frame in SRAM1. The client, offline queue and HTTP parser reserve
  15,312, 1,384 and 608 bytes respectively. Bulk CPU objects use SRAM1 to
  leave DTCM room for stacks, normal data and BSS.
- **Measured reservations, estimated timing.** The DAC ping-pong buffer is
  4,608 bytes. One half holds 1,152 mono 16-bit samples, one MPEG-1 Layer III
  frame after downmix. At 44.1 kHz each half gives about 26.1 ms to refill
  while the other plays, with 52.2 ms across both halves. SD latency and
  decoder execution time still need bench measurement.
- **Measured reservations.** One 320 × 20 RGB565 display band uses 12,800
  bytes versus 153,600 bytes (150 KiB) for a full frame. Each of the 12 bands
  must finish transferring before its storage is reused. The SD staging
  area holds four 512-byte sectors (2,048 bytes) for grouped reads. These
  three buffers total 19,456 bytes in the 32-byte-aligned DMA section.
- **Estimated FatFs footprint, measured reservation.** Budget 1,800 bytes
  for FatFs R0.15 with fixed 512-byte sectors and `FF_FS_TINY=0`. One volume
  window and each of two open files need a sector, leaving 88 bytes per
  object for metadata and padding. This assumes a basic FAT configuration.
  Check `sizeof(FATFS)`, `sizeof(FIL)` and any LFN/exFAT work areas against
  the actual port. Its internal windows would need the SD staging path or
  equivalent cache handling if used directly for DMA.

## DMA and cache assumptions

**DOC.** The STM32F730 CMSIS header identifies the SRAM banks and both L1
caches. QSPI uses the main 256 KiB XIP slot on this board. Sources are the
[project memory map](../hardware/memory-map.md) and the
[device header](../../firmware/third_party/cmsis_device_f7/Include/stm32f730xx.h).

**HYP pending RM0431 bus-matrix verification.** The expected STM32F7 route
from DMA1/DMA2 to DTCM is through the Cortex-M7 AHBS slave interface. CPU
access through its dedicated DTCM port does not determine DMA reachability.
For DAC and SPI the relevant path is the selected DMA stream between SRAM
and the peripheral data register. For SDMMC and indirect-mode QUADSPI
transfers, verify the specific controller, FIFO request, stream mapping and
accessible memory slave in RM0431. A CPU fetch from memory-mapped QSPI proves
nothing about those paths. The linker places every declared DMA buffer in
SRAM1 and checks its complete extent. No driver depends on the DTCM route.

**INC.** Cache capacity per side (4 or 8 KiB) is unverified in the permitted
offline sources. Check DS12535 for the exact part, or read CCSIDR separately
for I-cache and D-cache on a future bench session. Cache capacity is separate
from the RAM budget. The BSP startup does not enable D-cache. Cache state at
entry from the official bootloader is unknown. See the [BSP startup](../../firmware/bsp/stm32f7/bsp.c).

**Driver design if D-cache is enabled.** Use an MPU region configured as
normal non-cacheable memory for DMA buffers, or maintain cache lines at each
ownership transfer. Clean transmit buffers with `SCB_CleanDCache_by_Addr`
before DMA reads. For receive buffers, invalidate dedicated complete lines
before handing them to DMA and after completion before CPU reads. Keep CPU
access out of in-flight buffers, observe the required barriers, and align
both ends to 32 bytes so maintenance cannot discard adjacent data. Alignment
alone does not change cacheability. See [CMSIS cache maintenance](../../firmware/third_party/cmsis_core/Include/cachel1_armv7.h).

## Stack budget

The linker reserves 32,768 bytes for main and 4,096 bytes for interrupts,
contiguously in DTCM. Startup sets MSP to the upper end. These are allowances
on a shared descending stack, without runtime isolation. The existing
`_sbrk` returns failure with `ENOMEM`. There is no heap reservation.

GCC's largest individual frame is **16,576 bytes** in `mp3dec_decode_frame`.
The 24,576-byte single-frame cap leaves 8,000 bytes above that measurement
and 8,192 bytes below the main reservation. The generated
`lunii-v2-app-sizecheck-stack.txt` lists individual frames and, with GCC 12+
call graphs, the largest summed direct-call path from each bounded function.
Recursion, indirect port calls, dynamic frames without a bound and missing
callee records produce unbounded paths. IRQ nesting, exception frames,
assembly and prebuilt library stack consumption still need separate
validation. Neither reserve is a measured runtime high-water mark.

## Iteration 3: map analysis and DTCM relief (2026-12-15)

Measured on `lunii-v2-app-sizecheck.elf` (full portable app, measurement only).

| Region | Before | After | Limit |
|---|---:|---:|---:|
| DTCM (data + bss + 32 KiB main stack + 4 KiB IRQ stack) | 56 512 B (92 %) | 39 104 B (64 %) | 45 056 B |
| SRAM1 | 106 496 B | 123 904 B | 163 840 B |
| QSPI (code + rodata + data image) | 47 696 B | 47 696 B | 229 376 B (139 264 B dual-boot, optional) |

Largest RAM objects: `ol_app` (52 KiB, SRAM1: system core, player, library, progress),
`s_tokens` (17 KiB, JSON tokens of `metadata.json`), `ol_abs` (15 KiB), band buffer
`ol_pixels` (12.5 KiB), MP3 decoder (10.7 KiB), audio DMA double buffer (4.5 KiB).

Changes:
- `s_tokens` moved from DTCM `.bss` to SRAM1 (`.ol_bulk_scratch`): it is parser scratch,
  not latency critical, and jsmn initialises every token it uses, so the region needs no
  zero fill. GNU ld detail: `EXCLUDE_FILE` must precede the file pattern
  (`EXCLUDE_FILE(x) *(.bss .bss.* COMMON)`); written inside the parentheses it only applies to
  the first section name, which silently kept `.bss.s_tokens` in DTCM.
- DTCM limit tightened from 60 KiB to 44 KiB to lock the gain (requirement tightened, not relaxed).
- Optional ADR 0012 budget `firmware/budget/lunii-v2-dualboot.json`: QSPI image ≤ 136 KiB
  (0x9005E000–0x9007FFFF). Reported at every build; `-DOL_ENFORCE_DUALBOOT_BUDGET=ON` makes
  it fail the build. Current margin: 91 568 B.

DMA and caches: DMA buffers stay in SRAM1 (`.ol_dma_buf`, 32-byte aligned). The D-cache is
disabled in all bring-up and diagnostic firmwares, so no cache maintenance is required yet.
When it is enabled, either mark `.ol_dma_buf` non-cacheable with the MPU (preferred) or clean
(TX) / invalidate (RX) the 32-byte aligned buffers around each transfer. DTCM is reachable by
DMA through the AHBS port on STM32F7 and is never cached, but it is reserved for stacks and
hot data.

Shared scratch between apps: application state already lives in one arena sized to the
largest app (ADR 0010); no per-app duplication was found. Remaining candidates: the 17 KiB JSON
token array and the 15 KiB ABS client buffers are never used at the same time (library scan vs
network sync) and could share one scratch region once the network service runs on V3.

Not measured yet (needs hardware): real stack high-water mark (static worst frame:
16.6 KiB in `mp3dec_decode_frame`, main stack 32 KiB), FatFs object sizes in the full image.
