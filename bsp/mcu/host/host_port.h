#ifndef BSP_MCU_HOST_PORT_H
#define BSP_MCU_HOST_PORT_H

#include <stdbool.h>
#include <stdint.h>
#include "core/ringbuf.h"
#include "hal/gpio.h"
#include "hal/uart.h"

struct hal_gpio_dev
{
    const char *name;
    uint32_t pin_id;
    bool initial_high;
};

struct hal_uart_dev
{
    uint32_t id;
    const char *name;
    ringbuf_t *rx_rb;
};

/**
 * @brief Enable or disable deterministic fake-tick mode for host unit tests.
 */
void host_time_set_fake_mode(bool enabled, uint32_t initial_ms);

/**
 * @brief Advance simulated time in fake-tick mode by @p delta_ms milliseconds.
 */
void host_time_advance_ms(uint32_t delta_ms);

#endif /* BSP_MCU_HOST_PORT_H */
