#ifndef BSP_MCU_AT32L021_PORT_H
#define BSP_MCU_AT32L021_PORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "at32l021.h"
#include "core/err.h"
#include "core/types.h"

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
    AT32L021_CLK_SRC_HEXT = 0,
    AT32L021_CLK_SRC_HICK_FALLBACK = 1,
} at32l021_clk_src_t;

/**
 * @brief Configure AT32L021 system clock to 80 MHz (HEXT 8 MHz -> PLL x10, HICK/2 -> PLL x20 fallback).
 * @param out_src Optional destination for the selected clock source.
 */
CORE_NODISCARD keel_err_t
at32l021_port_clock_init_80mhz(at32l021_clk_src_t *out_src);

/**
 * @brief Initialize the 1 kHz SysTick monotonic timebase backing osal_port_tick_ms().
 */
CORE_NODISCARD keel_err_t at32l021_port_time_init(void);

/**
 * @brief Initialize an AT32L021 USART peripheral for polling diagnostic TX/RX.
 */
CORE_NODISCARD keel_err_t at32l021_uart_init(const at32l021_uart_cfg_t *cfg,
                                             uint32_t baudrate);

/**
 * @brief Synchronously transmit @p len bytes over an AT32L021 USART with timeout.
 */
CORE_NODISCARD keel_err_t at32l021_uart_write(const at32l021_uart_cfg_t *cfg,
                                              const uint8_t *data, size_t len,
                                              uint32_t timeout_ms);

/**
 * @brief Emergency SysTick-free USART write using bounded register polling.
 * @note  Safe when PRIMASK=1 (e.g., assert/panic paths).
 */
void at32l021_uart_write_emergency(const at32l021_uart_cfg_t *cfg,
                                   const uint8_t *data, size_t len);

#endif /* BSP_MCU_AT32L021_PORT_H */
