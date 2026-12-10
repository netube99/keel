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

    /* ~40 kHz LICK / 64 = 625 ticks/s; clamp to 12-bit max reload (4095 -> 6552 ms) */
    if (timeout_ms >= 6552u)
    {
        reload = 4095u;
    }
    else
    {
        reload = (timeout_ms * 625u) / 1000u;
        if (reload < 1u)
        {
            reload = 1u;
        }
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
