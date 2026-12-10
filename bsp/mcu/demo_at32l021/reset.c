#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"
#include "core/reset.h"
#include "mcu_port.h"

static bool g_reset_latched = false;
static uint32_t g_reset_cause = KEEL_RESET_NONE;
static uint32_t g_reset_raw = 0u;

static uint32_t normalize_hw_reset(uint32_t crm_ctrlsts, bool standby_flag)
{
    uint32_t cause = KEEL_RESET_NONE;

    if (standby_flag)
    {
        cause |= KEEL_RESET_STANDBY;
    }
    if ((crm_ctrlsts & (1u << 29u)) != 0u)
    {
        cause |= KEEL_RESET_WDT;
    }
    if ((crm_ctrlsts & (1u << 30u)) != 0u)
    {
        cause |= KEEL_RESET_WWDT;
    }
    if ((crm_ctrlsts & (1u << 28u)) != 0u)
    {
        cause |= KEEL_RESET_SW;
    }
    if ((crm_ctrlsts & (1u << 27u)) != 0u)
    {
        cause |= KEEL_RESET_POR;
    }
    if ((crm_ctrlsts & (1u << 26u)) != 0u)
    {
        cause |= KEEL_RESET_PIN;
    }
    if ((crm_ctrlsts & (1u << 31u)) != 0u)
    {
        cause |= KEEL_RESET_LOW_PWR;
    }
    return cause;
}

static void latch_reset_impl(bool allow_handoff_inherit)
{
    bool standby_flag = false;

    if (g_reset_latched)
    {
        return;
    }
    g_reset_latched = true;

    if (allow_handoff_inherit && keel_boot_inherit_reset(&g_reset_cause, &g_reset_raw))
    {
        return;
    }

    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    standby_flag = (pwc_flag_get(PWC_STANDBY_FLAG) != RESET);
    if (standby_flag)
    {
        pwc_flag_clear(PWC_STANDBY_FLAG);
    }

    g_reset_raw = CRM->ctrlsts;
    CRM->ctrlsts_bit.rstfc = TRUE;
    g_reset_cause = normalize_hw_reset(g_reset_raw, standby_flag);
}

void at32l021_port_reset_latch_early(void)
{
    latch_reset_impl(true);
}

uint32_t keel_boot_hw_reset_cause(uint32_t *out_raw)
{
    /* Bootloader always latches physical hardware reset flags directly (never inherits handoff) */
    latch_reset_impl(false);
    if (out_raw != NULL)
    {
        *out_raw = g_reset_raw;
    }
    return g_reset_cause;
}

const char *keel_bsp_reset_reason(void)
{
    latch_reset_impl(true);
    return keel_reset_cause_str(g_reset_cause, "UNKNOWN");
}
