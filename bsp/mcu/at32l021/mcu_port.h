#ifndef BSP_MCU_AT32L021_PORT_H
#define BSP_MCU_AT32L021_PORT_H

#include <stdbool.h>
#include <stdint.h>
#include "at32l021.h"
#include "core/ringbuf.h"
#include "hal/gpio.h"
#include "hal/uart.h"

struct hal_gpio_dev
{
    gpio_type *port;
    uint16_t pin;
    crm_periph_clock_type crm_clk;
    gpio_mode_type mode;
    gpio_pull_type pull;
    gpio_output_type out_type;
    gpio_drive_type drive;
    bool initial_high;
};

struct hal_uart_dev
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
    ringbuf_t *rx_rb;
};

/**
 * @brief Feed incoming UART RX bytes into @p dev->rx_rb from the USART ISR.
 */
void at32l021_uart_rx_isr(const hal_uart_dev_t *dev);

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

#endif /* BSP_MCU_AT32L021_PORT_H */
