#include "bsp/keel_bsp.h"
#include "mcu_port.h"

#define CLOCK_POLL_TIMEOUT 0x10000u

/* Reason: linker script symbol and GNU ld --wrap=SystemInit entry points */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
extern uint32_t _isr_vector_start[];
extern void __real_SystemInit(void);
KEEL_USED void __wrap_SystemInit(void);

/*
 * Read-only vendor system_at32f435_437.c enables FPU CPACR and hardcodes SCB->VTOR = FLASH_BASE.
 * Wrapping SystemInit restores VTOR to the active image's linked vector table immediately after
 * vendor early init, keeping third_party/ strictly read-only.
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

keel_err_t at32f437_port_clock_init(const at32f437_clock_cfg_t *cfg, at32f437_clk_src_t *out_src)
{
    keel_err_t err = KEEL_OK;
    uint32_t count = CLOCK_POLL_TIMEOUT;
    at32f437_clk_src_t src = AT32F437_CLK_SRC_HICK_FALLBACK;

    if ((cfg == NULL) || (cfg->pll_ms == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    /* All 4 NVIC priority bits as preemption priority (required by CM4F FreeRTOS). */
    NVIC_SetPriorityGrouping(0u);
    at32f437_port_reset_latch_early();
    crm_reset();

    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_ldo_output_voltage_set(cfg->ldo_voltage);
    flash_clock_divider_set(cfg->flash_clk_div);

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
        src = AT32F437_CLK_SRC_HEXT;
        crm_pll_config(CRM_PLL_SOURCE_HEXT, cfg->pll_ns, cfg->pll_ms, cfg->pll_fr);
    }
    else
    {
        src = AT32F437_CLK_SRC_HICK_FALLBACK;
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
        crm_pll_config(CRM_PLL_SOURCE_HICK, cfg->pll_ns, cfg->pll_ms, cfg->pll_fr);
    }

    crm_clock_source_enable(CRM_CLOCK_SOURCE_PLL, TRUE);
    err = wait_crm_flag(CRM_PLL_STABLE_FLAG, CLOCK_POLL_TIMEOUT);
    if (err != KEEL_OK)
    {
        return err;
    }

    crm_ahb_div_set(CRM_AHB_DIV_1);
    crm_apb2_div_set(cfg->apb2_div);
    crm_apb1_div_set(cfg->apb1_div);

    crm_auto_step_mode_enable(TRUE);
    crm_sysclk_switch(CRM_SCLK_PLL);
    while ((crm_sysclk_switch_status_get() != CRM_SCLK_PLL) && (count > 0u))
    {
        count--;
    }
    crm_auto_step_mode_enable(FALSE);
    if (crm_sysclk_switch_status_get() != CRM_SCLK_PLL)
    {
        return KEEL_ERR_TIMEOUT;
    }

    system_core_clock_update();
    if (out_src != NULL)
    {
        *out_src = src;
    }
    return KEEL_OK;
}

uint32_t keel_bsp_cpu_clock_hz(void)
{
    return system_core_clock;
}
