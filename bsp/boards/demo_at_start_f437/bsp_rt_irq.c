#include "board_priv.h"
#include "bsp/keel_bsp.h"
#include "core/log.h"
#include "core/port.h"

/* TMR7 runs at 2 kHz (500 us = 144,000 cycles @ 288 MHz) ABOVE FreeRTOS BASEPRI ceiling. */
#define RT_TMR7_DIV 287u
#define RT_TMR7_PERIOD 499u
#define RT_EXPECTED_CYCLES 144000u

static volatile uint32_t g_rt_isr_count = 0u;
static volatile uint32_t g_rt_last_cyccnt = 0u;
static volatile uint32_t g_rt_max_jitter = 0u;
static volatile bool g_rt_hw_active = false;

keel_err_t board_rt_irq_start(void)
{
    /* Enable ARM Cortex-M4 DWT cycle counter for hardware jitter measurement. */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0u;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    g_rt_isr_count = 0u;
    g_rt_last_cyccnt = DWT->CYCCNT;
    g_rt_max_jitter = 0u;
    g_rt_hw_active = true;

    crm_periph_clock_enable(CRM_TMR7_PERIPH_CLOCK, TRUE);
    tmr_base_init(TMR7, RT_TMR7_PERIOD, RT_TMR7_DIV);
    tmr_flag_clear(TMR7, TMR_OVF_FLAG);
    tmr_interrupt_enable(TMR7, TMR_OVF_INT, TRUE);
    nvic_irq_enable(TMR7_GLOBAL_IRQn, BOARD_IRQ_PRIO_HARD_RT, 0u);
    tmr_counter_enable(TMR7, TRUE);
    return KEEL_OK;
}

void board_rt_irq_get_stats(board_rt_irq_stats_t *out_stats)
{
    uint32_t irq = 0u;

    if (out_stats == NULL)
    {
        return;
    }

    irq = keel_irq_save();
    out_stats->isr_count = g_rt_isr_count;
    out_stats->max_jitter_cycles = g_rt_max_jitter;
    out_stats->period_cycles = RT_EXPECTED_CYCLES;
    keel_irq_restore(irq);
}

/*
 * Strong board override of weak keel_bsp_fault_emergency_hook():
 * Runs inside HardFault_Handler / KEEL_ASSERT with IRQs masked before fault log & reset.
 * Immediately stops active timers/DMA, switches to lockless panic log, and lights alert LED.
 */
void keel_bsp_fault_emergency_hook(void)
{
    if (g_rt_hw_active)
    {
        TMR6->ctrl1_bit.tmren = FALSE;
        TMR7->ctrl1_bit.tmren = FALSE;
        DMA1_CHANNEL1->ctrl_bit.chen = FALSE;
    }
#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR
    keel_log_enter_panic_mode(NULL, NULL);
#endif
    /* Active-low LEDs: red heartbeat ON, yellow/green OFF. */
    BOARD_LED_PORT->scr = (uint16_t)(BOARD_ST_LED_PIN | BOARD_AL_LED_PIN);
    BOARD_LED_PORT->clr = BOARD_HB_LED_PIN;
}

/*
 * Above-syscall hard-RT ISR (Pri 2 < configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5):
 * Never masked by FreeRTOS critical sections or BASEPRI-clamped RTT locks.
 * Contract: strictly NO FreeRTOS APIs, NO keel_tick_ms(), and NO KEEL_LOG_* calls here.
 */
/* Reason: fixed CMSIS Cortex-M4F IRQ vector name */
void TMR7_GLOBAL_IRQHandler(void)
{
    if (tmr_interrupt_flag_get(TMR7, TMR_OVF_FLAG) != RESET)
    {
        uint32_t now = DWT->CYCCNT;

        tmr_flag_clear(TMR7, TMR_OVF_FLAG);
        if (g_rt_isr_count > 0u)
        {
            uint32_t delta = now - g_rt_last_cyccnt;
            uint32_t jitter = (delta >= RT_EXPECTED_CYCLES) ? (delta - RT_EXPECTED_CYCLES)
                                                            : (RT_EXPECTED_CYCLES - delta);
            if (jitter > g_rt_max_jitter)
            {
                g_rt_max_jitter = jitter;
            }
        }
        g_rt_last_cyccnt = now;
        g_rt_isr_count++;
    }
}
