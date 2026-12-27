#include "board_memmap.h"

ENTRY(Reset_Handler)

#if defined(KEEL_TARGET_SLOT_BOOT)
#define BOARD_SLOT_ORIGIN BOARD_BOOT_ORIGIN
#define BOARD_SLOT_SIZE   BOARD_BOOT_SIZE
#elif defined(KEEL_TARGET_SLOT_APP)
#define BOARD_SLOT_ORIGIN BOARD_APP_ORIGIN
#define BOARD_SLOT_SIZE   BOARD_APP_SIZE
#else
#error "Unsupported or missing KEEL_TARGET_SLOT"
#endif

MEMORY
{
  FLASH     (rx)  : ORIGIN = BOARD_SLOT_ORIGIN,      LENGTH = BOARD_SLOT_SIZE
  RAM       (xrw) : ORIGIN = BOARD_RAM_PHYS_ORIGIN,  LENGTH = BOARD_RAM_SIZE
  RAM_FAULT (rw)  : ORIGIN = BOARD_RAM_FAULT_ORIGIN, LENGTH = BOARD_RAM_FAULT_SIZE
}

#include "bsp/mcu/common/cortex_m_sections.ld.inc"
