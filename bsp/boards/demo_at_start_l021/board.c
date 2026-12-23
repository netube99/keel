#include "board_priv.h"

#include "bsp/keel_bsp.h"
#include "core/log.h"
#include "core/types.h"
#include "cortex_m.h"

#if BOARD_DIAG_USE_RTT
#include "segger_rtt_sink.h"
#endif

/* AT-START-L021 mounts an 8 MHz HEXT crystal: x10 -> 80 MHz (HICK/2 4 MHz x20 fallback) */
static const at32l021_clock_cfg_t g_board_clk_cfg = {
    .use_hext = true,
    .hext_pll_mult = CRM_PLL_MULT_10,
    .hick_div2_pll_mult = CRM_PLL_MULT_20,
    .flash_wait_cycles = FLASH_WAIT_CYCLE_2,
    .ldo_voltage = PWC_LDO_OUTPUT_1V2,
};

static at32l021_clk_src_t g_clk_src = AT32L021_CLK_SRC_HICK_8MHZ;

keel_err_t keel_bsp_clock_init(void)
{
    keel_err_t err = at32l021_port_clock_init(&g_board_clk_cfg, &g_clk_src);

    if (err != KEEL_OK)
    {
        return err;
    }
    return cortex_m_systick_init();
}

keel_err_t board_clock_resume(void)
{
    return at32l021_port_clock_resume(&g_board_clk_cfg, &g_clk_src);
}

const char *keel_bsp_clock_desc(void)
{
    if (g_clk_src == AT32L021_CLK_SRC_HICK_8MHZ)
    {
        return "HICK 8MHz (reset default)";
    }
    if (g_clk_src == AT32L021_CLK_SRC_HICK_FALLBACK)
    {
        return "HICK/2 4MHz -> PLL 80MHz (HEXT fallback)";
    }
    return "HEXT 8MHz -> PLL 80MHz";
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
