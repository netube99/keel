#include "board_memmap.h"
#include "bsp/keel_bsp.h"
#include "core/types.h"
#include "cortex_m.h"

/**
 * Minimal boot-slot target: inspect (never clear) the persisted fault record, then
 * validate the APP slot vector table and jump with the pure Cortex-M primitive.
 * Image format, rollback and OTA protocols belong to the product or MCUboot.
 */
int main(void)
{
    (void)keel_bsp_peek_fault(NULL);
    cortex_m_jump_to_image((uint32_t)KEEL_SLOT_APP_ORIGIN);
}
