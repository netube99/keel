#ifndef BSP_MCU_COMMON_CORTEX_M_H
#define BSP_MCU_COMMON_CORTEX_M_H

#include <stdint.h>
#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Return the active CPU core clock frequency in Hz.
 * @note  Implemented by each MCU clock module (e.g., bsp/mcu/<mcu>/clock.c).
 */
uint32_t bsp_cpu_clock_hz(void);

/**
 * @brief Initialize the 1 kHz SysTick monotonic timebase backing osal_port_tick_ms().
 */
CORE_NODISCARD keel_err_t cortex_m_systick_init(void);

/**
 * @brief Optional board-level emergency hook invoked before fault persistence and reset.
 * @note  Default weak implementation is a no-op. Safety-critical boards (e.g., motor
 *        drives, power stages) should override this to immediately disable outputs.
 */
void bsp_fault_emergency_hook(void);

void SysTick_Handler(void);
void NMI_Handler(void);
void HardFault_Handler(void);
#ifndef KEEL_USE_FREERTOS
void SVC_Handler(void);
void PendSV_Handler(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* BSP_MCU_COMMON_CORTEX_M_H */
