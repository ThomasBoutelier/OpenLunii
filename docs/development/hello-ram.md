# V3 RAM execution proof

**Compiled only, 2026-12-16.** No run on a physical target. These two
diagnostics exercise startup, the internal clock and SysTick. Neither
links the board profile or application. They are separate from the
application size measurement and from any future persistent loader.

## Build and verify without a device

Run from the repository root with the [pinned toolchain](toolchain.md).
The standard `make firmware` includes both targets. For a minimal build,
repeat these commands with another build directory to compare the raw
binaries. Debug information in ELFs may contain build paths.

```sh
cmake -S firmware -B build/hello-review -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/arm-none-eabi.cmake"
cmake --build build/hello-review --target lunii-v3-hello-ram lunii-v3-hello-watch-ram
python3 -m unittest discover -s scripts -p 'test_check_hello.py'
```

With ARM GNU 14.3.rel1 and default MinSizeRel, both .bin files matched
byte for byte across two independent build directories on the same Mac.
The [linker layout](../../firmware/linker/stm32f730_ram.ld) and generated
.map files give the following half-open offsets from 0x20000000.

| Section or property | UART | Watch |
|---|---:|---:|
| Vectors | 0x0000–0x01E0 | 0x0000–0x01E0 |
| Code and constants | 0x01E0–0x0584 | 0x01E0–0x0400 |
| Init/fini arrays and data | 0x0584–0x0590 | 0x0400–0x040C |
| BSS | 0x0590–0x05B4 | 0x040C–0x0430 |
| Alignment and stack reservation | 0x05B4–0x25B8 | 0x0430–0x2430 |
| Binary bytes / 4096 | 1424 | 1036 |
| PT_LOAD memory bytes / 16384 | 9656 | 9264 |

The linker reserves 8192 bytes when checking fit. The actual initial
stack pointer is 0x20040000 at the top of SRAM and grows downwards.
The reservation in the table is accounting space. It does not show
runtime stack location or measured peak usage. Static sections fit in
DTCM (first 64 KiB, DOC, [memory budget](../architecture/memory-budget.md)).
The new limits are local regression budgets for these tiny diagnostics,
with room for toolchain variation. Other targets keep their own budgets.

The [post-link check](../../scripts/check_hello.py) requires a single
SRAM segment, matching raw length, agreement between the reset vector, Reset_Handler
and the ELF entry point, an initial
stack at the top of SRAM and the expected set of linked `ol_` symbols.
The [negative tests](../../scripts/test_check_hello.py) mutate reports,
vectors and dependency lists. These checks complement the common SRAM
guard. They cannot establish electrical safety or successful execution.

## What to observe later

1. Follow the [V3 bench readiness checks](v3-bench-readiness.md) on an authorized
   development target. Stop on any identity, voltage, wiring or protection
   mismatch. No programming or protection change is needed by these builds.
2. Select the corresponding **ELF** only during an approved RAM session.
   Never select the application sizecheck. The watch variant needs only
   debugger access. It does not initialize UART or GPIO. The current
   bench runner opens a serial port and detaches GDB, so watch validation
   requires a separate reviewed RAM session with a debugger attached. Observe the
   unsigned 32-bit symbol `ol_hello_seconds` in a debugger watch window.
   If live sampling is unavailable, compare two halted readings separated
   by at least three seconds of **running** time. The counter should
   advance once per second while running. This is a visual indication on
   the host. An on-device visual indication remains deferred until the
   backlight drive circuit, limits and polarity are validated.
3. For the UART variant, first verify the console wiring in the
   [V3 connection drawing](v3-bench-readiness.md#connection-drawing-and-evidence). UART4 TX on PA0 and RX on PA1
   are DOC-D per the [board map](../hardware/gpio-matrix.md). Observe
   at 115200 baud, 8N1 with a compatible 3.3 V receive-only adapter and
   shared ground. Keep the original ELF filename. The session runner
   recognizes the UART variant by name and sends no commands for it.
   Leave adapter TX and power disconnected. Expect a single
   OpenLunii banner then `tick 1`, `tick 2` and so on, one line per second.
4. Stop for unexpected resets, a stationary counter during execution or
   abnormal electrical behaviour. Record the variant, device alias, date,
   timing and sanitized observations locally. One banner or a readable
   memory location alone is insufficient proof. Repeated increments and
   stable execution are required before recording hardware validation.
