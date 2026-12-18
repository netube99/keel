#ifndef BSP_MCU_COMMON_CORTEX_M_H
#define BSP_MCU_COMMON_CORTEX_M_H

#include <stdint.h>
#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief Start or reconfigure the 1 kHz baremetal SysTick timebase backing keel_tick_ms(). */
KEEL_NODISCARD keel_err_t cortex_m_systick_init(void);

/** @brief Atomically advance the baremetal millisecond tick after DeepSleep/STOP wakeup. */
void cortex_m_systick_advance(uint32_t delta_ms);

/**
 * @brief Validate the target vector table and atomically launch the image.
 *
 * Masks IRQs, stops SysTick, clears NVIC and (on CM3+) fault-enable/BASEPRI/FPU state,
 * relocates VTOR, resets CONTROL to privileged MSP, restores reset PRIMASK state, then
 * switches MSP and branches without returning. Requires VTOR-capable Cortex-M.
 */
KEEL_NORETURN void cortex_m_jump_to_image(uint32_t vector_addr);

void SysTick_Handler(void);
void NMI_Handler(void);
void HardFault_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_MCU_COMMON_CORTEX_M_H */
