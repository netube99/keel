#include "board_priv.h"
#include "core/port.h"
#include "cortex_m.h"

#define POWER_INIT_TIMEOUT_MS 100u
#define POWER_MIN_SLEEP_MS 20u
#define POWER_MAX_SLEEP_MS 2000u /* Stay safely below 4000 ms WDT (USD_DEPSLP_WDT_CONTINUE) */
#define POWER_HICK_POLL_LIMIT 0x10000u

keel_err_t board_power_init(void)
{
    exint_init_type exint_cfg;
    uint32_t start_ms = keel_tick_ms();

    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_battery_powered_domain_access(TRUE);

    /* Use internal LICK (~40 kHz) so ERTC wakeup works without relying on an external LEXT. */
    crm_clock_source_enable(CRM_CLOCK_SOURCE_LICK, TRUE);
    while (crm_flag_get(CRM_LICK_STABLE_FLAG) == RESET)
    {
        if (keel_tick_elapsed(start_ms, POWER_INIT_TIMEOUT_MS))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }

    crm_ertc_clock_select(CRM_ERTC_CLOCK_LICK);
    crm_ertc_clock_enable(TRUE);
    (void)ertc_wait_update();
    (void)ertc_wakeup_enable(FALSE);
    ertc_wakeup_clock_set(ERTC_WAT_CLK_ERTCCLK_DIV16); /* ~40 kHz / 16 = 2500 Hz */
    ertc_flag_clear(ERTC_WATF_FLAG);
    ertc_interrupt_enable(ERTC_WAT_INT, TRUE);

    exint_default_para_init(&exint_cfg);
    exint_cfg.line_enable = TRUE;
    exint_cfg.line_mode = EXINT_LINE_INTERRUPT;
    exint_cfg.line_select = EXINT_LINE_20;
    exint_cfg.line_polarity = EXINT_TRIGGER_RISING_EDGE;
    exint_init(&exint_cfg);
    exint_flag_clear(EXINT_LINE_20);
    nvic_irq_enable(ERTC_IRQn, 1u, 0u);
    return KEEL_OK;
}

keel_err_t board_deepsleep_ms(uint32_t duration_ms, uint32_t *out_slept_ms)
{
    uint32_t ticks = 0u;
    uint32_t poll = POWER_HICK_POLL_LIMIT;
    uint32_t irq = 0u;
    uint32_t slept_ms = 0u;
    keel_err_t err = KEEL_OK;

    if ((duration_ms < POWER_MIN_SLEEP_MS) || (duration_ms > POWER_MAX_SLEEP_MS))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    /* 2500 Hz WAT clock -> ticks = duration_ms * 5 / 2. */
    ticks = (duration_ms * 5u) / 2u;

    /* Mask IRQs across DeepSleep entry, clock restore, and tick compensation (ARCHITECTURE §2). */
    irq = keel_irq_save();

    /* Stop SysTick and clear any pending tick so WFI cannot wake prematurely. */
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;

    (void)ertc_wakeup_enable(FALSE);
    ertc_flag_clear(ERTC_WATF_FLAG);
    exint_flag_clear(EXINT_LINE_20);
    ertc_wakeup_counter_set(ticks - 1u);
    (void)ertc_wakeup_enable(TRUE);

    /* Step down to HICK + 1.1 V LDO per AT32L021 DeepSleep reference sequence. */
    crm_sysclk_switch(CRM_SCLK_HICK);
    while ((crm_sysclk_switch_status_get() != CRM_SCLK_HICK) && (poll > 0u))
    {
        poll--;
    }
    pwc_ldo_output_voltage_set(PWC_LDO_OUTPUT_1V1);
    PWC->ctrl_bit.lpsel = FALSE;
    pwc_voltage_regulate_set(PWC_REGULATOR_LOW_POWER);

    SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
    __DSB();
    __WFI();
    SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;

    /* Restore 1.2 V LDO and 80 MHz PLL without crm_reset(), keeping ADC divider intact. */
    err = board_clock_resume();
    (void)ertc_wakeup_enable(FALSE);

    slept_ms = (ertc_flag_get(ERTC_WATF_FLAG) != RESET) ? duration_ms : (duration_ms / 2u);
    SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
    cortex_m_systick_advance(slept_ms);

    ertc_bpr_data_write(ERTC_DT1, ertc_bpr_data_read(ERTC_DT1) + 1u);
    keel_irq_restore(irq);

    if (out_slept_ms != NULL)
    {
        *out_slept_ms = slept_ms;
    }
    return err;
}

uint32_t board_deepsleep_count_get(void)
{
    return ertc_bpr_data_read(ERTC_DT1);
}

/* Reason: fixed CMSIS Cortex-M0+ IRQ vector name */
void ERTC_IRQHandler(void)
{
    if (ertc_flag_get(ERTC_WATF_FLAG) != RESET)
    {
        ertc_flag_clear(ERTC_WATF_FLAG);
        exint_flag_clear(EXINT_LINE_20);
    }
}
