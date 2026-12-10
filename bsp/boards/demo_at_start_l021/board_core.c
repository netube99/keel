#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"
#include "board_internal.h"
#include "cortex_m.h"
#include "mcu_port.h"

#include "core/types.h"

/* AT-START-L021 mounts an 8 MHz HEXT crystal: x10 -> 80 MHz (HICK/2 4 MHz x20 fallback) */
static const at32l021_clock_cfg_t g_board_clk_cfg = {
    .use_hext = true,
    .hext_pll_mult = CRM_PLL_MULT_10,
    .hick_div2_pll_mult = CRM_PLL_MULT_20,
    .flash_wait_cycles = FLASH_WAIT_CYCLE_2,
    .ldo_voltage = PWC_LDO_OUTPUT_1V2,
};

static at32l021_clk_src_t g_clk_src = AT32L021_CLK_SRC_HICK_8MHZ;

KEEL_WEAK void board_diag_deinit(void)
{
}

KEEL_WEAK void keel_bsp_emergency_write(const char *data, size_t len)
{
    KEEL_UNUSED(data);
    KEEL_UNUSED(len);
}

keel_err_t keel_bsp_clock_init(void)
{
    keel_err_t err = at32l021_port_clock_init(&g_board_clk_cfg, &g_clk_src);
    if (err != KEEL_OK)
    {
        return err;
    }

    return cortex_m_systick_init();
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

void keel_boot_pre_jump_hook(void)
{
    board_diag_deinit();
    at32l021_port_clock_deinit_hick();
}

void keel_boot_pre_reboot_hook(void)
{
    board_diag_deinit();
}
