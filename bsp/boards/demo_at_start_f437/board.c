#include "board_priv.h"

#include "bsp/keel_bsp.h"
#include "core/log.h"
#include "core/types.h"
#include "cortex_m.h"

#if BOARD_DIAG_USE_RTT
#include "segger_rtt_sink.h"
#endif

/* AT-START-F437 mounts an 8 MHz HEXT crystal: (8 MHz * 144) / (1 * 4) = 288 MHz (HICK fallback) */
static const at32f437_clock_cfg_t g_board_clk_cfg = {
    .use_hext = true,
    .pll_ns = 144u,
    .pll_ms = 1u,
    .pll_fr = CRM_PLL_FR_4,
    .apb1_div = CRM_APB1_DIV_2,
    .apb2_div = CRM_APB2_DIV_2,
    .flash_clk_div = FLASH_CLOCK_DIV_3,
    .ldo_voltage = PWC_LDO_OUTPUT_1V3,
};

static at32f437_clk_src_t g_clk_src = AT32F437_CLK_SRC_HICK_8MHZ;

keel_err_t keel_bsp_clock_init(void)
{
    keel_err_t err = at32f437_port_clock_init(&g_board_clk_cfg, &g_clk_src);

    if (err != KEEL_OK)
    {
        return err;
    }

#ifndef KEEL_USE_FREERTOS
    return cortex_m_systick_init();
#else
    /* CM3+ FreeRTOS requires 0 subpriority bits before starting the scheduler. */
    NVIC_SetPriorityGrouping(0u);
    return KEEL_OK;
#endif
}

const char *keel_bsp_clock_desc(void)
{
    if (g_clk_src == AT32F437_CLK_SRC_HICK_8MHZ)
    {
        return "HICK 8MHz (reset default)";
    }
    if (g_clk_src == AT32F437_CLK_SRC_HICK_FALLBACK)
    {
        return "HICK 8MHz -> PLL 288MHz (HEXT fallback)";
    }
    return "HEXT 8MHz -> PLL 288MHz";
}

keel_err_t keel_bsp_diag_init(void)
{
#if BOARD_DIAG_USE_RTT
    bsp_rtt_init();
#endif

#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR
#if BOARD_DIAG_USE_RTT
    keel_log_init(bsp_rtt_log_sink, NULL);
#else
    keel_log_init(NULL, NULL);
#endif
#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_DEBUG
    keel_log_set_level(KEEL_LOG_LEVEL_DEBUG);
#else
    keel_log_set_level(KEEL_LOG_LEVEL_INFO);
#endif
#endif

    return KEEL_OK;
}

void keel_bsp_emergency_write(const char *data, size_t len)
{
#if BOARD_DIAG_USE_RTT
    bsp_rtt_log_sink(data, len, NULL);
#else
    KEEL_UNUSED(data);
    KEEL_UNUSED(len);
#endif
}
