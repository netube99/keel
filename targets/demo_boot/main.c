#include "board_memmap.h"
#include "bsp/keel_bsp.h"
#include "core/types.h"
#include "cortex_m.h"

/**
 * Minimal boot-slot target: inspect (never clear) the persisted fault record so APP can
 * consume it via keel_bsp_last_fault(), then validate APP's vector table and jump with
 * the atomic Cortex-M primitive. Image format, signing, and rollback belong to the product.
 */
int main(void)
{
    keel_bsp_fault_info_t fault;

    if (keel_bsp_peek_fault(&fault))
    {
        /* Product bootloaders may count crash loops here without clearing .ram_fault. */
        KEEL_UNUSED(fault.type);
    }
    cortex_m_jump_to_image((uint32_t)KEEL_SLOT_APP_ORIGIN);
}
