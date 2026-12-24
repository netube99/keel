#include "board_memmap.h"
#include "bsp/keel_bsp.h"
#include "bsp/mcu/common/cortex_m.h"

int main(void)
{
    if (keel_bsp_clock_init() != KEEL_OK)
    {
        keel_bsp_fatal(KEEL_ERR_FAIL);
    }

    /* Inspect .ram_fault without clearing so the app slot can still report it. */
    (void)keel_bsp_peek_fault(NULL);
    cortex_m_jump_to_image(BOARD_APP_ORIGIN);
}
