#ifndef BSP_MCU_DEMO_AT32F437_PORT_H
#define BSP_MCU_DEMO_AT32F437_PORT_H

#include <stdbool.h>
#include <stddef.h>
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

typedef struct
{
    usart_type *usart;
    crm_periph_clock_type usart_clk;
    gpio_type *tx_port;
    uint16_t tx_pin;
    gpio_pins_source_type tx_pin_source;
    gpio_mux_sel_type tx_mux;
    crm_periph_clock_type tx_gpio_clk;
} at32f437_uart_cfg_t;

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

/**
 * @brief Initialize an AT32F437 USART peripheral as a minimal TX-only diagnostic port.
 */
KEEL_NODISCARD keel_err_t at32f437_uart_init(const at32f437_uart_cfg_t *cfg, uint32_t baudrate);

/**
 * @brief Synchronously transmit @p len bytes over an AT32F437 USART with timeout.
 */
KEEL_NODISCARD keel_err_t at32f437_uart_write(const at32f437_uart_cfg_t *cfg, const uint8_t *data,
                                              size_t len, uint32_t timeout_ms);

/**
 * @brief Emergency SysTick-free USART write using bounded register polling.
 * @note  Safe when PRIMASK=1 (e.g., assert/panic paths).
 */
void at32f437_uart_write_emergency(const at32f437_uart_cfg_t *cfg, const uint8_t *data, size_t len);

#endif /* BSP_MCU_DEMO_AT32F437_PORT_H */
