/* Shared Cortex-M GNU ld sections template, #included by a board's board.ld.S.
 * Expects board_memmap.h and MEMORY { FLASH, RAM, RAM_FAULT } to be defined beforehand.
 */

_sram_start = ORIGIN(RAM);
_sram_end = ORIGIN(RAM) + LENGTH(RAM);
_Min_Stack_Size = KEEL_MIN_STACK_SIZE;

PHDRS
{
  text PT_LOAD FLAGS(5); /* R | X */
  data PT_LOAD FLAGS(6); /* R | W */
#ifdef KEEL_LD_EXTRA_PHDRS_INC
#include KEEL_LD_EXTRA_PHDRS_INC
#endif
}

SECTIONS
{
  .isr_vector : ALIGN(KEEL_VTOR_ALIGN)
  {
    . = ALIGN(KEEL_VTOR_ALIGN);
    _isr_vector_start = .;
    KEEP(*(.isr_vector))
    . = ALIGN(4);
    _isr_vector_end = .;
  } >FLASH :text
  /* .fw_info sits immediately after the vector table (no fixed offset). */
  .fw_info :
  {
    . = ALIGN(4);
    KEEP(*(.fw_info))
    . = ALIGN(4);
  } >FLASH :text
  .note.gnu.build-id :
  {
    . = ALIGN(4);
    KEEP(*(.note.gnu.build-id))
    . = ALIGN(4);
  } >FLASH :text
  .text :
  {
    . = ALIGN(4);
    *(.text)
    *(.text*)
    *(.glue_7)
    *(.glue_7t)
    *(.vfp11_veneer)
    *(.v4_bx)
    *(.eh_frame*)
    KEEP(*(.init))
    KEEP(*(.fini))
    . = ALIGN(4);
    _etext = .;
  } >FLASH :text
  .rodata :
  {
    . = ALIGN(4);
    *(.rodata)
    *(.rodata*)
    . = ALIGN(4);
  } >FLASH :text
  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >FLASH :text
  .ARM :
  {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } >FLASH :text
  .preinit_array :
  {
    PROVIDE_HIDDEN(__preinit_array_start = .);
    KEEP(*(.preinit_array*))
    PROVIDE_HIDDEN(__preinit_array_end = .);
  } >FLASH :text
  .init_array :
  {
    PROVIDE_HIDDEN(__init_array_start = .);
    KEEP(*(SORT(.init_array.*)))
    KEEP(*(.init_array*))
    PROVIDE_HIDDEN(__init_array_end = .);
  } >FLASH :text
  .fini_array :
  {
    PROVIDE_HIDDEN(__fini_array_start = .);
    KEEP(*(SORT(.fini_array.*)))
    KEEP(*(.fini_array*))
    PROVIDE_HIDDEN(__fini_array_end = .);
  } >FLASH :text
  /* Stack at the bottom of usable RAM: overflow faults before touching .data/.bss. */
  ._stack (NOLOAD) :
  {
    . = ALIGN(8);
    _sstack = .;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
    _estack = .;
  } >RAM :NONE
  /* Fault entry switches MSP here when the active MSP has too little headroom left. */
  _fault_stack_floor = _sstack + 512;
  .noinit (NOLOAD) :
  {
    . = ALIGN(4);
    *(.noinit)
    *(.noinit*)
    . = ALIGN(4);
  } >RAM :NONE
  _sidata = LOADADDR(.data);
  .data : ALIGN(4)
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data)
    *(.data*)
    *(.tm_clone_table)
    *(.jcr)
    . = ALIGN(4);
#ifndef KEEL_LD_CUSTOM_RAMFUNC
    *(.ramfunc)
    *(.ramfunc*)
#endif
    /* Anchor word keeps the data PT_LOAD non-empty even when boot has no initialized data. */
    LONG(0)
    . = ALIGN(32);
    _edata = .;
  } >RAM AT> FLASH :data
  . = ALIGN(4);
  .bss (NOLOAD) :
  {
    _sbss = .;
    __bss_start__ = _sbss;
    *(.bss)
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
    PROVIDE(end = .);
    PROVIDE(_end = .);
  } >RAM :NONE
/* Extra board/vendor sections: bind (NOLOAD) sections to :NONE so they do not inherit .data Flash LMA. */
#ifdef KEEL_LD_EXTRA_SECTIONS_INC
#include KEEL_LD_EXTRA_SECTIONS_INC
#endif
  /* Fault blackbox pinned at the top of physical SRAM; identical across boot/app slots. */
  .ram_fault (NOLOAD) :
  {
    . = ALIGN(64);
    _sram_fault = .;
    KEEP(*(.ram_fault))
    KEEP(*(.ram_fault*))
    . = ALIGN(4);
    _eram_fault = .;
  } >RAM_FAULT :NONE
  /* Standard non-allocatable metadata & DWARF 2-5 sections (keeps --orphan-handling=warn clean). */
  .comment 0 : { *(.comment) }
  .debug_info     0 : { *(.debug_info .gnu.linkonce.wi.*) }
  .debug_abbrev   0 : { *(.debug_abbrev) }
  .debug_line     0 : { *(.debug_line .debug_line.* .debug_line_end) }
  .debug_frame    0 : { *(.debug_frame) }
  .debug_str      0 : { *(.debug_str) }
  .debug_loc      0 : { *(.debug_loc) }
  .debug_ranges   0 : { *(.debug_ranges) }
  .debug_aranges  0 : { *(.debug_aranges) }
  .debug_pubnames 0 : { *(.debug_pubnames) }
  .debug_pubtypes 0 : { *(.debug_pubtypes) }
  .debug_macinfo  0 : { *(.debug_macinfo) }
  .debug_types    0 : { *(.debug_types) }
  .debug_addr     0 : { *(.debug_addr) }
  .debug_line_str 0 : { *(.debug_line_str) }
  .debug_loclists 0 : { *(.debug_loclists) }
  .debug_macro    0 : { *(.debug_macro) }
  .debug_names    0 : { *(.debug_names) }
  .debug_rnglists 0 : { *(.debug_rnglists) }
  .debug_str_offsets 0 : { *(.debug_str_offsets) }
  .debug_sup      0 : { *(.debug_sup) }
  .ARM.attributes 0 : { KEEP(*(.ARM.attributes)) KEEP(*(.gnu.attributes)) }
  /DISCARD/ : { *(.note.GNU-stack) *(.gnu.lto_*) *(.iplt) *(.igot.plt) *(.rel.iplt) }
}

/* Link-time invariants: vector alignment, fault blackbox, strong HardFault, stack bounds. */
ASSERT(KEEL_VTOR_ALIGN >= 128, "KEEL_VTOR_ALIGN must be at least 128 B")
ASSERT((KEEL_VTOR_ALIGN & (KEEL_VTOR_ALIGN - 1)) == 0, "KEEL_VTOR_ALIGN must be a power of two")
ASSERT(SIZEOF(.isr_vector) <= KEEL_VTOR_ALIGN, "vector table exceeds KEEL_VTOR_ALIGN")
ASSERT(SIZEOF(.fw_info) == 64, ".fw_info must be exactly 64 bytes")
ASSERT((_sidata & 3) == 0, "_sidata must be 4-byte aligned")
ASSERT(((ORIGIN(FLASH) & (KEEL_VTOR_ALIGN - 1)) == 0) &&
       ((ADDR(.isr_vector) & (KEEL_VTOR_ALIGN - 1)) == 0), "vector table violates KEEL_VTOR_ALIGN")
ASSERT(((LENGTH(RAM_FAULT) & (LENGTH(RAM_FAULT) - 1)) == 0) &&
       ((ADDR(.ram_fault) & (LENGTH(RAM_FAULT) - 1)) == 0),
       ".ram_fault must be naturally aligned to its power-of-two size")
ASSERT(SIZEOF(.ram_fault) > 0, ".ram_fault must not be empty")
ASSERT(HardFault_Handler != Default_Handler, "HardFault_Handler fell back to Default_Handler")
ASSERT(_Min_Stack_Size >= 640, "_Min_Stack_Size must be at least 640 B for fault stack recovery")
ASSERT(_fault_stack_floor <= _estack, "fault rescue floor must stay inside the configured stack")
ASSERT(_estack <= (ORIGIN(RAM) + LENGTH(RAM)), "._stack overflows usable RAM")
ASSERT(((ORIGIN(RAM) + LENGTH(RAM)) <= ORIGIN(RAM_FAULT)) ||
       ((ORIGIN(RAM_FAULT) + LENGTH(RAM_FAULT)) <= ORIGIN(RAM)),
       "RAM and RAM_FAULT regions overlap")
