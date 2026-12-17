#ifndef BSP_BOARDS_DEMO_AT_START_L021_BOARD_MEMMAP_H
#define BSP_BOARDS_DEMO_AT_START_L021_BOARD_MEMMAP_H

/*
 * AT32L021C8T7 on AT-START-L021 V1.0: 64 KB Flash, 9 KB SRAM.
 * Single source of truth for C17 static assertions and the preprocessed board.ld.S.
 */
#ifdef __LINKER__
#define KEEL_ADDR(x) x
#else
#include "core/types.h"
#define KEEL_ADDR(x) (x##U)
#endif

#define PHYS_FLASH_ORIGIN KEEL_ADDR(0x08000000)
#define PHYS_FLASH_SIZE KEEL_ADDR(0x00010000) /* 64 KB */
#define PHYS_RAM_ORIGIN KEEL_ADDR(0x20000000)
#define PHYS_RAM_SIZE KEEL_ADDR(0x00002400)        /* 9 KB */
#define KEEL_FLASH_PAGE_SIZE KEEL_ADDR(0x00000400) /* 1 KB erase page */
#define KEEL_VTOR_ALIGN KEEL_ADDR(0x00000100)      /* Cortex-M0+ 256 B vector alignment */
#define KEEL_FAULT_RAM_SIZE KEEL_ADDR(0x00000040)  /* 64 B top-of-SRAM fault blackbox */
#define KEEL_MIN_STACK_SIZE KEEL_ADDR(0x00000800)  /* 2 KB stack floor at bottom of RAM */

/* Firmware slots: BOOT 12 KB @ 0x08000000, APP 52 KB @ 0x08003000. */
#define KEEL_SLOT_BOOT_ORIGIN KEEL_ADDR(0x08000000)
#define KEEL_SLOT_BOOT_SIZE KEEL_ADDR(0x00003000)
#define KEEL_SLOT_APP_ORIGIN KEEL_ADDR(0x08003000)
#define KEEL_SLOT_APP_SIZE KEEL_ADDR(0x0000D000)

#if defined(KEEL_TARGET_SLOT_BOOT)
#define KEEL_ACTIVE_FLASH_ORIGIN KEEL_SLOT_BOOT_ORIGIN
#define KEEL_ACTIVE_FLASH_SIZE KEEL_SLOT_BOOT_SIZE
#elif defined(KEEL_TARGET_SLOT_APP)
#define KEEL_ACTIVE_FLASH_ORIGIN KEEL_SLOT_APP_ORIGIN
#define KEEL_ACTIVE_FLASH_SIZE KEEL_SLOT_APP_SIZE
#elif defined(KEEL_TARGET_SLOT)
#error "Unknown KEEL_TARGET_SLOT for demo_at_start_l021 (expected BOOT or APP)"
#else
#define KEEL_ACTIVE_FLASH_ORIGIN PHYS_FLASH_ORIGIN
#define KEEL_ACTIVE_FLASH_SIZE PHYS_FLASH_SIZE
#endif

#ifndef __LINKER__
KEEL_STATIC_ASSERT((PHYS_FLASH_ORIGIN % KEEL_VTOR_ALIGN) == 0u, "Flash base must be VTOR aligned");
KEEL_STATIC_ASSERT((KEEL_SLOT_BOOT_ORIGIN % KEEL_VTOR_ALIGN) == 0u, "BOOT must be VTOR aligned");
KEEL_STATIC_ASSERT((KEEL_SLOT_APP_ORIGIN % KEEL_VTOR_ALIGN) == 0u, "APP must be VTOR aligned");
KEEL_STATIC_ASSERT(KEEL_SLOT_BOOT_ORIGIN >= PHYS_FLASH_ORIGIN, "BOOT slot below physical Flash");
KEEL_STATIC_ASSERT(KEEL_SLOT_APP_ORIGIN >= PHYS_FLASH_ORIGIN, "APP slot below physical Flash");
KEEL_STATIC_ASSERT((KEEL_SLOT_BOOT_SIZE % KEEL_FLASH_PAGE_SIZE) == 0u, "BOOT must be page aligned");
KEEL_STATIC_ASSERT((KEEL_SLOT_APP_SIZE % KEEL_FLASH_PAGE_SIZE) == 0u, "APP must be page aligned");
KEEL_STATIC_ASSERT((KEEL_SLOT_BOOT_ORIGIN + KEEL_SLOT_BOOT_SIZE) <= KEEL_SLOT_APP_ORIGIN,
                   "BOOT and APP slots overlap");
KEEL_STATIC_ASSERT((KEEL_SLOT_APP_ORIGIN + KEEL_SLOT_APP_SIZE) <=
                       (PHYS_FLASH_ORIGIN + PHYS_FLASH_SIZE),
                   "APP slot exceeds physical Flash");
KEEL_STATIC_ASSERT((KEEL_ACTIVE_FLASH_ORIGIN + KEEL_ACTIVE_FLASH_SIZE) <=
                       (PHYS_FLASH_ORIGIN + PHYS_FLASH_SIZE),
                   "Active slot exceeds physical Flash");
KEEL_STATIC_ASSERT((KEEL_FAULT_RAM_SIZE % 32u) == 0u, "Fault RAM must be 32-byte aligned");
KEEL_STATIC_ASSERT(KEEL_FAULT_RAM_SIZE >= 64u, "Fault RAM must hold the 64 B record");
KEEL_STATIC_ASSERT((PHYS_RAM_ORIGIN % 32u) == 0u, "RAM base must be 32-byte aligned");
KEEL_STATIC_ASSERT((KEEL_MIN_STACK_SIZE % 8u) == 0u, "Stack size must be 8-byte aligned");
KEEL_STATIC_ASSERT((KEEL_MIN_STACK_SIZE + KEEL_FAULT_RAM_SIZE) < PHYS_RAM_SIZE,
                   "Stack and fault RAM must fit inside SRAM");
#endif /* __LINKER__ */

#endif /* BSP_BOARDS_DEMO_AT_START_L021_BOARD_MEMMAP_H */
