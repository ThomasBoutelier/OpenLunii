/* SPDX-License-Identifier: GPL-3.0-only */
/* Measurement only. Never load on hardware. */
ENTRY(Reset_Handler)

MEMORY
{
  QSPI (rx)  : ORIGIN = 0x90000000, LENGTH = 256K
  DTCM (rw) : ORIGIN = 0x20000000, LENGTH = 64K
  SRAM1 (rw) : ORIGIN = 0x20010000, LENGTH = 176K
  SRAM2 (rw) : ORIGIN = 0x2003C000, LENGTH = 16K
}

SECTIONS
{
  .isr_vector :
  {
    __vector_table = .;
    KEEP(*(.isr_vector))
  } > QSPI

  /* Include the boot header gap in the measured image span. */
  .lunii_header 0x90000400 :
  {
    LONG(0xFFFFFFFF)
  } > QSPI

  .text :
  {
    . = ALIGN(4);
    KEEP(*libopenlunii_app_target.a:*(.text* .rodata*))
    KEEP(*bsp.c.obj(.text*))
    KEEP(*syscalls.c.obj(.text*))
    *(.text*)
    *(.rodata*)
    KEEP(*(.init))
    KEEP(*(.fini))
    . = ALIGN(4);
  } > QSPI

  .ARM.exidx : { *(.ARM.exidx*) } > QSPI

  .preinit_array : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } > QSPI
  .init_array :    { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .); } > QSPI
  .fini_array :    { PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .); } > QSPI

  _sidata = LOADADDR(.data);
  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > DTCM AT > QSPI

  .bss (NOLOAD) :
  {
    . = ALIGN(4);
    _sbss = .;
    __bss_start__ = _sbss;
    /* EXCLUDE_FILE placed before the file pattern applies to every section name. */
    EXCLUDE_FILE(*libopenlunii_app_target.a:ol_metadata.c.obj) *(.bss .bss.* COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
  } > DTCM

  .ol_main_stack (NOLOAD) : ALIGN(8) { . += 32K; } > DTCM
  .ol_irq_stack (NOLOAD) : ALIGN(8) { . += 4K; _estack = .; } > DTCM
  /* Large, rarely used parser scratch (JSON tokens, ~17 KiB) is not
   * latency critical: keep it out of DTCM, which holds the stacks. jsmn_parse()
   * initialises every token it uses, so this region needs no zeroing. */
  .ol_bulk_scratch (NOLOAD) : ALIGN(4)
  {
    *libopenlunii_app_target.a:ol_metadata.c.obj(.bss .bss.* COMMON)
  } > SRAM1

  .ol_bulk (NOLOAD) : { KEEP(*(.ol_bulk)) } > SRAM1
  .ol_dma_buf (NOLOAD) : ALIGN(32)
  {
    KEEP(*(.ol_dma_buf .ol_dma_buf.*))
    . = ALIGN(32);
  } > SRAM1
  ASSERT(ADDR(.ol_dma_buf) >= ORIGIN(SRAM1) &&
         ADDR(.ol_dma_buf) + SIZEOF(.ol_dma_buf) <= ORIGIN(SRAM1) + LENGTH(SRAM1),
         "DMA storage must fit in SRAM1")
  ASSERT(_estack <= ORIGIN(DTCM) + LENGTH(DTCM), "DTCM stack overflow")

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
