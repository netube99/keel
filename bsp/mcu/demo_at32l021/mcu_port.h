#ifndef BSP_MCU_DEMO_AT32L021_PORT_H
#define BSP_MCU_DEMO_AT32L021_PORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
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

typedef struct
{
    usart_type *usart;
    crm_periph_clock_type usart_clk;
    gpio_type *tx_port;
    uint16_t tx_pin;
    gpio_pins_source_type tx_pin_source;
    gpio_mux_sel_type tx_mux;
    crm_periph_clock_type tx_gpio_clk;
    gpio_type *rx_port;
    uint16_t rx_pin;
    gpio_pins_source_type rx_pin_source;
    gpio_mux_sel_type rx_mux;
    crm_periph_clock_type rx_gpio_clk;
} at32l021_uart_cfg_t;

typedef enum
{
    AT32L021_CLK_SRC_HICK_8MHZ = 0,
    AT32L021_CLK_SRC_HEXT = 1,
    AT32L021_CLK_SRC_HICK_FALLBACK = 2,
} at32l021_clk_src_t;

/**
 * @brief Configure AT32L021 system clock using board-supplied crystal/PLL parameters.
 *        Falls back to internal HICK/2 -> PLL if external crystal (HEXT) times out.
 * @param cfg     Board clock tree parameters (crystal/PLL multiplier/wait states).
 * @param out_src Optional destination for the selected clock source.
 */
KEEL_NODISCARD keel_err_t at32l021_port_clock_init(const at32l021_clock_cfg_t *cfg,
                                                   at32l021_clk_src_t *out_src);

/**
 * @brief Safely return AT32L021 system clock to default 8 MHz HICK before Boot -> App jump.
 */
void at32l021_port_clock_deinit_hick(void);

/**
 * @brief Latch hardware reset/wakeup cause before clock reset clears CRM flags.
 */
void at32l021_port_reset_latch_early(void);

/**
 * @brief Initialize an AT32L021 USART peripheral for polling diagnostic TX/RX.
 */
KEEL_NODISCARD keel_err_t at32l021_uart_init(const at32l021_uart_cfg_t *cfg, uint32_t baudrate);

/**
 * @brief Flush pending TX bytes (bounded poll) and disable an AT32L021 USART before jump.
 */
void at32l021_uart_deinit(const at32l021_uart_cfg_t *cfg);

/**
 * @brief Synchronously transmit @p len bytes over an AT32L021 USART with timeout.
 */
KEEL_NODISCARD keel_err_t at32l021_uart_write(const at32l021_uart_cfg_t *cfg, const uint8_t *data,
                                              size_t len, uint32_t timeout_ms);

/**
 * @brief Emergency SysTick-free USART write using bounded register polling.
 * @note  Safe when PRIMASK=1 (e.g., assert/panic paths).
 */
void at32l021_uart_write_emergency(const at32l021_uart_cfg_t *cfg, const uint8_t *data, size_t len);

#endif /* BSP_MCU_DEMO_AT32L021_PORT_H */
