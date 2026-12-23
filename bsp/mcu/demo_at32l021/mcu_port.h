#ifndef BSP_MCU_DEMO_AT32L021_PORT_H
#define BSP_MCU_DEMO_AT32L021_PORT_H

#include <stdbool.h>
#include "at32l021.h"
#include "core/err.h"
#include "core/types.h"

typedef struct
{
    bool use_hext;
    crm_pll_mult_type hext_pll_mult;
    crm_pll_mult_type hick_div2_pll_mult;
    flash_wait_cycle_type flash_wait_cycles;
    pwc_ldo_output_voltage_type ldo_voltage;
} at32l021_clock_cfg_t;

typedef enum
{
    AT32L021_CLK_SRC_HICK_8MHZ = 0,
    AT32L021_CLK_SRC_HEXT = 1,
    AT32L021_CLK_SRC_HICK_FALLBACK = 2,
} at32l021_clk_src_t;

/**
 * @brief Configure AT32L021 system clock using board-supplied crystal/PLL parameters.
 *        Falls back to internal HICK/2 -> PLL if external crystal (HEXT) times out.
 */
KEEL_NODISCARD keel_err_t at32l021_port_clock_init(const at32l021_clock_cfg_t *cfg,
                                                   at32l021_clk_src_t *out_src);

/**
 * @brief Restore LDO voltage and PLL system clock after DeepSleep wakeup without
 *        calling crm_reset() (preserves peripheral clocks and ADC divider).
 */
KEEL_NODISCARD keel_err_t at32l021_port_clock_resume(const at32l021_clock_cfg_t *cfg,
                                                     at32l021_clk_src_t *out_src);

/** @brief Latch hardware reset/wakeup cause before clock reset clears CRM flags. */
void at32l021_port_reset_latch_early(void);

#endif /* BSP_MCU_DEMO_AT32L021_PORT_H */
