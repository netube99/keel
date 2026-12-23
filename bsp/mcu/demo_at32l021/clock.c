#include "bsp/keel_bsp.h"
#include "mcu_port.h"

#define CLOCK_POLL_TIMEOUT 0x10000u

/* Reason: linker script symbol and GNU ld --wrap=SystemInit entry points */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
extern uint32_t _isr_vector_start[];
extern void __real_SystemInit(void);
KEEL_USED void __wrap_SystemInit(void);

/*
 * Read-only vendor system_at32l021.c hardcodes SCB->VTOR = FLASH_BASE | 0x0.
 * Wrapping SystemInit restores VTOR to the active image's linked vector table
 * immediately after vendor early init, keeping third_party/ strictly read-only.
 */
KEEL_USED void __wrap_SystemInit(void)
{
    __real_SystemInit();
    SCB->VTOR = (uint32_t)(uintptr_t)&_isr_vector_start[0];
    __DSB();
    __ISB();
}
/* NOLINTEND(cert-dcl37-c,readability-identifier-naming) */

static keel_err_t wait_crm_flag(uint32_t flag, uint32_t max_polls)
{
    uint32_t count = max_polls;
    while ((crm_flag_get(flag) != SET) && (count > 0u))
    {
        count--;
    }
    return (crm_flag_get(flag) == SET) ? KEEL_OK : KEEL_ERR_TIMEOUT;
}

/* SDK CRM_PLL_MULT_n enum encodes factor n as n-2 below 16, and n-1 from 16 upward. */
static uint32_t pll_mult_factor(crm_pll_mult_type mult)
{
    uint32_t raw = (uint32_t)mult;

    return (raw < 14u) ? (raw + 2u) : (raw + 1u);
}

static keel_err_t clock_enable_pll(const at32l021_clock_cfg_t *cfg, at32l021_clk_src_t *out_src)
{
    keel_err_t err = KEEL_OK;
    uint32_t count = CLOCK_POLL_TIMEOUT;
    at32l021_clk_src_t src = AT32L021_CLK_SRC_HICK_FALLBACK;

    flash_psr_set(cfg->flash_wait_cycles);
    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_ldo_output_voltage_set(cfg->ldo_voltage);

    if (cfg->use_hext)
    {
        crm_clock_source_enable(CRM_CLOCK_SOURCE_HEXT, TRUE);
        err = wait_crm_flag(CRM_HEXT_STABLE_FLAG, CLOCK_POLL_TIMEOUT);
    }
    else
    {
        err = KEEL_ERR_NOT_SUPPORTED;
    }

    if (err == KEEL_OK)
    {
        src = AT32L021_CLK_SRC_HEXT;
        crm_pll_config(CRM_PLL_SOURCE_HEXT, cfg->hext_pll_mult);
    }
    else
    {
        src = AT32L021_CLK_SRC_HICK_FALLBACK;
        if (cfg->use_hext)
        {
            crm_clock_source_enable(CRM_CLOCK_SOURCE_HEXT, FALSE);
        }
        crm_clock_source_enable(CRM_CLOCK_SOURCE_HICK, TRUE);
        err = wait_crm_flag(CRM_HICK_STABLE_FLAG, CLOCK_POLL_TIMEOUT);
        if (err != KEEL_OK)
        {
            return err;
        }
        /* crm_pll_config(CRM_PLL_SOURCE_HICK) feeds HICK/2 (4 MHz) into PLL */
        crm_pll_config(CRM_PLL_SOURCE_HICK, cfg->hick_div2_pll_mult);
    }

    crm_clock_source_enable(CRM_CLOCK_SOURCE_PLL, TRUE);
    err = wait_crm_flag(CRM_PLL_STABLE_FLAG, CLOCK_POLL_TIMEOUT);
    if (err != KEEL_OK)
    {
        return err;
    }

    crm_sysclk_switch(CRM_SCLK_PLL);
    while ((crm_sysclk_switch_status_get() != CRM_SCLK_PLL) && (count > 0u))
    {
        count--;
    }
    if (crm_sysclk_switch_status_get() != CRM_SCLK_PLL)
    {
        return KEEL_ERR_TIMEOUT;
    }

    /* Derive HCLK locally (AHB/APB dividers are 1) instead of SDK system_core_clock_update(),
       whose 64-bit PLL path pulls __aeabi_uldivmod in on Cortex-M0+. */
    if (src == AT32L021_CLK_SRC_HEXT)
    {
        system_core_clock = HEXT_VALUE * pll_mult_factor(cfg->hext_pll_mult);
    }
    else
    {
        system_core_clock = (HICK_VALUE >> 1u) * pll_mult_factor(cfg->hick_div2_pll_mult);
    }

    if (out_src != NULL)
    {
        *out_src = src;
    }
    return KEEL_OK;
}

keel_err_t at32l021_port_clock_init(const at32l021_clock_cfg_t *cfg, at32l021_clk_src_t *out_src)
{
    if (cfg == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    at32l021_port_reset_latch_early();
    crm_reset();
    crm_ahb_div_set(CRM_AHB_DIV_1);
    crm_apb2_div_set(CRM_APB2_DIV_1);
    crm_apb1_div_set(CRM_APB1_DIV_1);
    return clock_enable_pll(cfg, out_src);
}

keel_err_t at32l021_port_clock_resume(const at32l021_clock_cfg_t *cfg, at32l021_clk_src_t *out_src)
{
    if (cfg == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    return clock_enable_pll(cfg, out_src);
}

uint32_t keel_bsp_cpu_clock_hz(void)
{
    return system_core_clock;
}
