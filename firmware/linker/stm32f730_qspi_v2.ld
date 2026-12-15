/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * STM32F730 / Lunii V2 — image « fa.bin » exécutée depuis la QSPI (XIP).
 *
 * EXPÉRIMENTAL, NE PAS INSTALLER SANS VALIDATION :
 *  - l'emplacement 0x90000000 et la taille de 256 Ko de la moitié
 *    « principale » de la QSPI sont confirmés par source documentaire
 *    (Lunii.RE, ANALYSIS.md) mais pas expérimentalement ;
 *  - le mot à l'offset 0x400 (« Firmware CRC offset ») est réservé ici et
 *    rempli par tools/firmware-flash/lunii_fw_v2.py, qui refuse de le faire
 *    tant que l'algorithme CRC n'a pas été confirmé sur une image officielle.
 *
 * Le bootloader Lunii configure la QSPI en mode mémoire avant de sauter à
 * l'image ; ce firmware ne doit donc PAS reconfigurer la QSPI (il s'exécute
 * depuis elle).
 */
ENTRY(Reset_Handler)

MEMORY
{
  QSPI (rx)  : ORIGIN = 0x90000000, LENGTH = 256K
  RAM  (xrw) : ORIGIN = 0x20000000, LENGTH = 256K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
_Min_Heap_Size = 0;
_Min_Stack_Size = 0x2000;

SECTIONS
{
  .isr_vector :
  {
    __vector_table = .;
    KEEP(*(.isr_vector))
  } > QSPI

  /* En-tête Lunii : mot à 0x90000400, valeur provisoire 0xFFFFFFFF. */
  .lunii_header 0x90000400 :
  {
    LONG(0xFFFFFFFF)
  } > QSPI

  .text :
  {
    . = ALIGN(4);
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
  } > RAM AT > QSPI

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
