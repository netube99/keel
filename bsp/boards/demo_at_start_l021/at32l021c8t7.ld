/* Linker script for AT32L021C8T7 (64KB Flash, 9KB SRAM)
 * Uses generated keel_memory_regions.ld (SSOT from memory_map.cmake) and the
 * shared Cortex-M sections template (bsp/mcu/common/keel_cortex_m_sections.ld).
 */

ENTRY(Reset_Handler)

INCLUDE keel_memory_regions.ld
INCLUDE keel_cortex_m_sections.ld
