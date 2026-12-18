#include "bsp/keel_bsp.h"
#include "core/reset.h"
#include "core/types.h"
#include "mcu_port.h"

static bool g_reset_latched = false;
static uint32_t g_reset_cause = KEEL_RESET_NONE;

/*
 * AT32L021 exposes NRST/POR/SW/WDT/WWDT/LOWPWR reset flags plus the PWC standby flag.
 * It has no dedicated brown-out reset latch; KEEL_RESET_BOR stays reserved in core for
 * MCUs that provide one.
 */
static uint32_t normalize_hw_reset(bool standby_flag)
{
    uint32_t cause = KEEL_RESET_NONE;

    if (standby_flag)
    {
        cause |= KEEL_RESET_STANDBY;
    }
    if (crm_flag_get(CRM_WDT_RESET_FLAG) == SET)
    {
        cause |= KEEL_RESET_WDT;
    }
    if (crm_flag_get(CRM_WWDT_RESET_FLAG) == SET)
    {
        cause |= KEEL_RESET_WWDT;
    }
    if (crm_flag_get(CRM_SW_RESET_FLAG) == SET)
    {
        cause |= KEEL_RESET_SW;
    }
    if (crm_flag_get(CRM_POR_RESET_FLAG) == SET)
    {
        cause |= KEEL_RESET_POR;
    }
    if (crm_flag_get(CRM_NRST_RESET_FLAG) == SET)
    {
        cause |= KEEL_RESET_PIN;
    }
    if (crm_flag_get(CRM_LOWPOWER_RESET_FLAG) == SET)
    {
        cause |= KEEL_RESET_LOW_PWR;
    }
    return cause;
}

void at32l021_port_reset_latch_early(void)
{
    bool standby_flag = false;

    if (g_reset_latched)
    {
        return;
    }
    g_reset_latched = true;

    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    standby_flag = (pwc_flag_get(PWC_STANDBY_FLAG) != RESET);
    if (standby_flag)
    {
        pwc_flag_clear(PWC_STANDBY_FLAG);
    }

    g_reset_cause = normalize_hw_reset(standby_flag);
    crm_flag_clear(CRM_ALL_RESET_FLAG);
}

uint32_t keel_bsp_reset_cause_bits(void)
{
    at32l021_port_reset_latch_early();
    return g_reset_cause;
}

const char *keel_bsp_reset_reason(void)
{
    return keel_reset_cause_str(keel_bsp_reset_cause_bits(), "UNKNOWN");
}
