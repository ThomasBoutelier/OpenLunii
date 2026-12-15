/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * STM32F730 — exécution ENTIÈREMENT EN RAM (chargement par SWD/GDB).
 *
 * Aucune section n'est placée en flash : `load` dans GDB n'écrit que dans la
 * RAM, le firmware Lunii d'origine (flash interne + QSPI) n'est pas touché.
 * Une coupure d'alimentation ou un reset fait redémarrer le firmware
 * d'origine. scripts/check_elf_regions.py vérifie cette propriété après
 * chaque compilation.
 *
 * RAM (RM0431, en-tête CMSIS stm32f730xx.h) :
 *   DTCM  0x20000000  64 Ko
 *   SRAM1 0x20010000 176 Ko
 *   SRAM2 0x2003C000  16 Ko     => bloc contigu de 256 Ko
 */
ENTRY(Reset_Handler)

MEMORY
{
  RAM (xrw) : ORIGIN = 0x20000000, LENGTH = 256K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
_Min_Heap_Size = 0;
_Min_Stack_Size = 0x2000;

SECTIONS
{
  /* Table des vecteurs en tête de RAM ; VTOR y est pointé par SystemInit. */
  .isr_vector :
  {
    . = ALIGN(512);
    __vector_table = .;
    KEEP(*(.isr_vector))
  } > RAM

  .text :
  {
    . = ALIGN(4);
    *(.text*)
    *(.rodata*)
    KEEP(*(.init))
    KEEP(*(.fini))
    . = ALIGN(4);
  } > RAM

  .ARM.exidx : { *(.ARM.exidx*) } > RAM

  .preinit_array : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } > RAM
  .init_array :    { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .); } > RAM
  .fini_array :    { PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .); } > RAM

  /* .data : adresse de chargement = adresse d'exécution (copie neutre). */
  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM
  _sidata = LOADADDR(.data);

  .bss (NOLOAD) :
  {
    . = ALIGN(4);
    _sbss = .;
    __bss_start__ = _sbss;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
  } > RAM

  ._user_heap_stack (NOLOAD) :
  {
    . = ALIGN(8);
    PROVIDE(end = .);
    PROVIDE(_end = .);
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } > RAM

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
