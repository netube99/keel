#ifndef BSP_MCU_DEMO_AT32F437_PORT_H
#define BSP_MCU_DEMO_AT32F437_PORT_H

#include <stdbool.h>
#include <stdint.h>
#include "at32f435_437.h"
#include "core/err.h"
#include "core/types.h"

typedef struct
{
    bool use_hext;
    uint16_t pll_ns;
    uint16_t pll_ms;
    crm_pll_fr_type pll_fr;
    crm_apb1_div_type apb1_div;
    crm_apb2_div_type apb2_div;
    flash_clock_divider_type flash_clk_div;
    pwc_ldo_output_voltage_type ldo_voltage;
} at32f437_clock_cfg_t;

typedef enum
{
    AT32F437_CLK_SRC_HICK_8MHZ = 0,
    AT32F437_CLK_SRC_HEXT = 1,
    AT32F437_CLK_SRC_HICK_FALLBACK = 2,
} at32f437_clk_src_t;

/**
 * @brief Configure AT32F437 system clock using board-supplied crystal/PLL parameters.
 *        Falls back to internal 8 MHz HICK -> PLL if external crystal (HEXT) times out.
 * @param cfg     Board clock tree parameters (PLL/bus dividers/flash divider/LDO).
 * @param out_src Optional destination for the selected clock source.
 */
KEEL_NODISCARD keel_err_t at32f437_port_clock_init(const at32f437_clock_cfg_t *cfg,
                                                   at32f437_clk_src_t *out_src);

/**
 * @brief Latch hardware reset/wakeup cause before clock reset clears CRM flags.
 */
void at32f437_port_reset_latch_early(void);

#endif /* BSP_MCU_DEMO_AT32F437_PORT_H */
