#include "bsp/keel_bsp.h"
#include "mcu_port.h"

static bool g_wdt_enabled = false;

keel_err_t keel_bsp_watchdog_init(uint32_t timeout_ms)
{
    uint32_t reload = 0u;

    if (timeout_ms == 0u)
    {
        return KEEL_OK;
    }

    /* ~40 kHz LICK / 64 = 625 ticks/s (1.6 ms/tick); period is (reload + 1) ticks.
       Round up so the watchdog never fires before timeout_ms; 4095 -> 6553.6 ms max. */
    if (timeout_ms >= 6554u)
    {
        reload = 4095u;
    }
    else
    {
        reload = (((timeout_ms * 625u) + 999u) / 1000u) - 1u;
    }

    wdt_register_write_enable(TRUE);
    wdt_divider_set(WDT_CLK_DIV_64);
    wdt_reload_value_set((uint16_t)reload);
    wdt_counter_reload();
    wdt_enable();
    g_wdt_enabled = true;
    return KEEL_OK;
}

void keel_bsp_watchdog_kick(void)
{
    if (g_wdt_enabled)
    {
        wdt_counter_reload();
    }
}
