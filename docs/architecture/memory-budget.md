# Lunii V3 RAM-only memory budget

`make firmware` links `build/firmware/lunii-v3-app-sizecheck.elf` for measurement only.
Never load this ELF. It includes the BSP, the complete portable app archive, the
renderer and fonts, minimp3, the networking client, and inert application ports.
The build emits an ELF, GNU link map and stack report for this target. The
RAM bring-up remains the hardware milestone; no OpenLunii firmware has run
on a device yet. The V3 is the only active target
([ADR 0014](../decisions/0014-v3-only-active-target.md)). The measurement layout is
[stm32f730_ram_app.ld](../../firmware/linker/stm32f730_ram_app.ld): code,
read-only data, writable data and buffers all reside in RAM.

## Measured cross-build

ARM GNU 14.3.rel1, Cortex-M7 hard-float, MinSizeRel (`-Os`). All figures are bytes.
A region's usage extends from its origin through its last occupied byte, including
alignment and gaps. SRAM1 holds code, read-only data, bulk storage and DMA
buffers. DTCM holds normal data, BSS and both stack reserves. The caps in
[the board budget](../../firmware/budget/lunii-v3-ram.json) leave integration
space. SRAM1's cap is physical capacity minus 4 KiB: the remaining margin
is thin and tracked as an integration blocker in the
[V3 migration audit](../development/v3-migration-audit.md).

| Region | Origin | Capacity | Measured | Build cap | Available before cap |
|---|---:|---:|---:|---:|---:|
| DTCM | 0x20000000 | 65,536 | 39,104 | 45,056 | 5,952 |
| SRAM1 (including code) | 0x20010000 | 180,224 | 170,464 | 176,128 | 5,664 |
| SRAM2 | 0x2003C000 | 16,384 | 0 | 14,336 | 14,336 |

Component limits remain unchanged in the RAM-only budget:

| Application archive component | Build cap (bytes) |
|---|---:|
| App and other core services | 10,240 |
| MP3 including minimp3 | 20,480 |
| Graphics, BMP, renderer and fonts | 7,168 |
| HTTP and Audiobookshelf | 14,336 |
| Portable hardware sequences/protocols | 4,096 |

The checker counts live archive input sections in file-backed ELF address
ranges. Component caps cover those archive objects only; region totals also
include startup, BSP, stubs, runtime libraries and linker padding. Future
integration adds code and storage; this image uses inert ports and is not
a runnable full hardware application.

## Static storage and design estimates

- **Measured.** The app object occupies 52,188 bytes in SRAM1. Its library
  holds 64 summaries in 11,016 bytes including counters and padding. Its
  25,860-byte scan workspace includes the 16 KiB JSON input and a parsed book.
  The separate jsmn token array occupies 17,408 bytes in SRAM1 scratch storage. A possible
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
caches. This RAM-only layout does not use a QSPI XIP slot. Sources are the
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
`lunii-v3-app-sizecheck-stack.txt` lists individual frames and, with GCC 12+
call graphs, the largest summed direct-call path from each bounded function.
Recursion, indirect port calls, dynamic frames without a bound and missing
callee records produce unbounded paths. IRQ nesting, exception frames,
assembly and prebuilt library stack consumption still need separate
validation. Neither reserve is a measured runtime high-water mark.

## DTCM relief and V3 layout

The JSON token array moved from DTCM `.bss` to SRAM1
(`.ol_bulk_scratch`): parser scratch is not latency critical, and jsmn
initialises every token it uses. The DTCM cap is 45,056 bytes (44 KiB).
Code now also occupies SRAM1; this is included in the 170,464-byte usage
above, not an additional allowance.

The former ADR 0012 dual-boot/QSPI budget and layout were removed by
[ADR 0014](../decisions/0014-v3-only-active-target.md). V2 work remains at
tag `v2-final`; see [legacy hardware](../hardware/legacy/README.md).
There is no dual-boot enforcement option in the current build.

DMA buffers remain in SRAM1 (`.ol_dma_buf`, 32-byte aligned). D-cache is
disabled in bring-up and diagnostic code; no runtime validation is implied.
If enabled later, use the cache ownership rules above. DTCM DMA reachability
remains HYP pending the bus-matrix verification described above.

Application state already uses one arena sized to the largest app
([ADR 0010](../decisions/0010-application-architecture.md)). Sharing JSON tokens
and networking scratch remains a possible optimisation, conditional on
proving their lifetimes disjoint.

Not measured on hardware: stack high-water marks, SD latency, decoder timing
and full-image FatFs integration. Static frame and region checks do not prove
runtime correctness or hardware support.
