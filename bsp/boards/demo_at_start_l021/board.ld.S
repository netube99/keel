#include "board_memmap.h"

ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx) : ORIGIN = KEEL_ACTIVE_FLASH_ORIGIN, LENGTH = KEEL_ACTIVE_FLASH_SIZE
    RAM (xrw) : ORIGIN = PHYS_RAM_ORIGIN, LENGTH = (PHYS_RAM_SIZE - KEEL_FAULT_RAM_SIZE)
    RAM_FAULT (rw) : ORIGIN = (PHYS_RAM_ORIGIN + PHYS_RAM_SIZE - KEEL_FAULT_RAM_SIZE),
                     LENGTH = KEEL_FAULT_RAM_SIZE
}

#include "cortex_m_sections.ld.inc"
