#include "mcu_port.h"
#include "core/osal_port.h"

static volatile uint32_t g_tick_ms = 0u;

#ifdef KEEL_USE_FREERTOS
extern void osal_freertos_systick_hook(void);
#endif

/* Reason: fixed CMSIS interrupt vector name */
void SysTick_Handler(void); /* NOLINT(readability-identifier-naming) */

void SysTick_Handler(void) /* NOLINT(readability-identifier-naming) */
{
    g_tick_ms++;
#ifdef KEEL_USE_FREERTOS
    osal_freertos_systick_hook();
#endif
}

keel_err_t at32l021_port_time_init(void)
{
    g_tick_ms = 0u;
    if (SysTick_Config(system_core_clock / 1000u) != 0u)
    {
        return KEEL_ERR_FAIL;
    }
    return KEEL_OK;
}

uint32_t osal_port_tick_ms(void)
{
    return g_tick_ms;
}

void osal_port_delay_ms(uint32_t ms)
{
    uint32_t start = g_tick_ms;
    uint32_t target = (ms < UINT32_MAX) ? (ms + 1u) : UINT32_MAX;

    if ((ms == 0u) || (__get_PRIMASK() != 0u))
    {
        return;
    }

    /* Wait until (ms + 1) tick edges elapse so delay is at least ms */
    while ((uint32_t)(g_tick_ms - start) < target)
    {
        __WFI();
    }
}
