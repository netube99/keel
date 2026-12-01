#ifndef HAL_TIME_H
#define HAL_TIME_H

#include <stdint.h>
#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Initialize the monotonic millisecond timebase (typically 1 kHz SysTick).
 * @note  Concurrency: Call once during Stage 1 initialization.
 * @note  ISR safety: NOT ISR-safe.
 */
CORE_NODISCARD keel_err_t hal_time_init(void);

/**
 * @brief Return monotonic milliseconds elapsed since @ref hal_time_init.
 * @note  Concurrency: Reentrant; atomic 32-bit read on 32-bit targets.
 * @note  ISR safety: ISR-safe.
 */
uint32_t hal_time_get_ms(void);

/**
 * @brief Busy-wait delay for at least @p ms milliseconds.
 * @note  Concurrency: Reentrant.
 * @note  ISR safety: NOT recommended in ISR; relies on timebase advancing.
 */
void hal_time_delay_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif /* HAL_TIME_H */
