#ifndef KEEL_CMSIS_HEADER
#error "Define KEEL_CMSIS_HEADER via keel_mcu_add_cortex_m() before compiling cortex_m_systick.c"
#endif

#include "cortex_m.h"

#if defined(KEEL_CORTEX_M_SYSTICK_NOOP)

keel_err_t cortex_m_systick_init(void)
{
    return KEEL_OK;
}

#else

#include KEEL_CMSIS_HEADER
#include "bsp/keel_bsp.h"
#include "core/assert.h"
#include "core/port.h"

static volatile uint32_t g_tick_ms = 0u;

void SysTick_Handler(void)
{
    g_tick_ms++;
}

keel_err_t cortex_m_systick_init(void)
{
    uint32_t ticks = keel_bsp_cpu_clock_hz() / 1000u;

    if ((ticks == 0u) || (SysTick_Config(ticks) != 0u))
    {
        return KEEL_ERR_FAIL;
    }
    return KEEL_OK;
}

void cortex_m_systick_advance(uint32_t delta_ms)
{
    uint32_t irq = keel_irq_save();

    g_tick_ms += delta_ms;
    keel_irq_restore(irq);
}

uint32_t keel_tick_ms(void)
{
    return g_tick_ms;
}

void keel_delay_ms(uint32_t ms)
{
    uint32_t start_ms = g_tick_ms;

    /* SysTick cannot preempt ISRs, masked PRIMASK, or an uninitialized timer; fail fast. */
    KEEL_ASSERT(__get_PRIMASK() == 0u);
    KEEL_ASSERT(__get_IPSR() == 0u);
    KEEL_ASSERT((SysTick->CTRL & (SysTick_CTRL_ENABLE_Msk | SysTick_CTRL_TICKINT_Msk)) ==
                (SysTick_CTRL_ENABLE_Msk | SysTick_CTRL_TICKINT_Msk));
    for (;;)
    {
        uint32_t irq = keel_irq_save();

        if (keel_tick_elapsed(start_ms, ms))
        {
            keel_irq_restore(irq);
            break;
        }
        keel_wfi_from_irq_disabled(irq);
    }
}

#endif /* KEEL_CORTEX_M_SYSTICK_NOOP */
