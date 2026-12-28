#include "board_memmap.h"
#include "bsp/keel_bsp.h"
#include "bsp/mcu/common/cortex_m.h"

int main(void)
{
    keel_err_t err = keel_bsp_clock_init();

    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    cortex_m_jump_to_image(BOARD_APP_ORIGIN);
}
