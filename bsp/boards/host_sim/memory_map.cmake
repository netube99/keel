# Logical memory map for host_sim (exercises the same SSOT validation & header pipeline as MCU boards,
# including homogenous A/B dual-slot OTA where app and app_b share FW_ID 2 with distinct SLOT_IDs)

set(KEEL_PHYS_FLASH_ORIGIN  0x08000000)
set(KEEL_PHYS_FLASH_SIZE    0x00040000) # 256 KB logical Flash
set(KEEL_FLASH_PAGE_SIZE    0x00000400) # 1 KB
set(KEEL_VTOR_ALIGN         0x00000100) # 256 B
set(KEEL_FW_INFO_OFFSET     0x00000100) # 256 B
set(KEEL_PHYS_RAM_ORIGIN    0x20000000)
set(KEEL_PHYS_RAM_SIZE      0x00010000) # 64 KB logical RAM

set(KEEL_FAULT_RAM_SIZE     0x00000040) # 64 B
set(KEEL_HANDOFF_RAM_SIZE   0x00000080) # 128 B

keel_mem_define_slot(boot  ORIGIN 0x08000000 SIZE 0x00004000 EXEC SLOT_ID 1 FW_ID 1) # 16 KB
keel_mem_define_slot(app   ORIGIN 0x08004000 SIZE 0x0001E000 EXEC SLOT_ID 2 FW_ID 2) # 120 KB (Slot A)
keel_mem_define_slot(app_b ORIGIN 0x08022000 SIZE 0x0001E000 EXEC SLOT_ID 3 FW_ID 2) # 120 KB (Slot B)
