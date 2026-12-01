#ifndef BSP_MCU_HOST_PORT_H
#define BSP_MCU_HOST_PORT_H

#include <stdbool.h>
#include <stdint.h>
#include "core/err.h"
#include "core/types.h"

/**
 * @brief Initialize the host monotonic clock backing osal_port_tick_ms().
 */
CORE_NODISCARD keel_err_t host_time_init(void);

/**
 * @brief Enable or disable deterministic fake-tick mode for host unit tests.
 */
void host_time_set_fake_mode(bool enabled, uint32_t initial_ms);

/**
 * @brief Advance simulated time in fake-tick mode by @p delta_ms milliseconds.
 */
void host_time_advance_ms(uint32_t delta_ms);

#endif /* BSP_MCU_HOST_PORT_H */
