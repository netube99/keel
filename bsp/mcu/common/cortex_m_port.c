#ifndef KEEL_CMSIS_HEADER
#error "Define KEEL_CMSIS_HEADER via keel_mcu_add_cortex_m() before compiling cortex_m_port.c"
#endif

#include KEEL_CMSIS_HEADER
#include "core/port.h"

uint32_t keel_irq_save(void)
{
    uint32_t state = __get_PRIMASK();

    __disable_irq();
    return state;
}

void keel_irq_restore(uint32_t state)
{
    __set_PRIMASK(state);
}

void keel_wfi_from_irq_disabled(uint32_t saved_state)
{
    /* Caller masked interrupts via keel_irq_save(); WFI runs with PRIMASK set (no lost wakeup),
       then the saved state is restored with ISB (ARM AN321) so a pending ISR runs immediately. */
    __DSB();
    __WFI();
    __set_PRIMASK(saved_state);
    __ISB();
}
