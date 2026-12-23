#ifndef BSP_BOARDS_DEMO_AT_START_L021_BOARD_H
#define BSP_BOARDS_DEMO_AT_START_L021_BOARD_H

#include <stdint.h>

#include "board_memmap.h"
#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* Vendor-SDK-free board-specific power management contract for AT-START-L021. */

#define BOARD_TAG "at_start_l021"

/** @brief Initialize ERTC wakeup timer (internal LICK) for DeepSleep wakeup. */
KEEL_NODISCARD keel_err_t board_power_init(void);

/**
 * @brief Enter DeepSleep for up to duration_ms (wakes early on PA0 button), restore
 *        80 MHz PLL and advance baremetal SysTick atomically with IRQs masked.
 */
KEEL_NODISCARD keel_err_t board_deepsleep_ms(uint32_t duration_ms, uint32_t *out_slept_ms);

/** @brief Read ERTC backup register counter of completed DeepSleep cycles. */
uint32_t board_deepsleep_count_get(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BOARDS_DEMO_AT_START_L021_BOARD_H */
