#ifndef CORE_PORT_H
#define CORE_PORT_H
#include "core/types.h"
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
/*
 * Five timebase/IRQ port primitives: declared in core/, implemented by bsp/ (link-time
 * contract). Keeps Zone A free of RTOS/vendor headers; missing implementations fail link.
 * Note: keel_irq_save() masks ALL interrupts (PRIMASK on Cortex-M, required for WFI & CM0+);
 * keep sections O(1) short and use native RTOS taskENTER_CRITICAL() (BASEPRI) in Zone B.
 */
KEEL_NODISCARD uint32_t keel_irq_save(void);
void keel_irq_restore(uint32_t state);
/* Caller is inside keel_irq_save: WFI while masked (prevents lost wakeups), then restore
 * saved_state; callers that retry must re-save before each iteration. */
void keel_wfi_from_irq_disabled(uint32_t saved_state);
/* Monotonic ms timebase (ISR-safe within RTOS syscall priority; forbidden in above-syscall
 * CM3+ ISRs). Task-context delay (FreeRTOS: scheduler must run). */
uint32_t keel_tick_ms(void);
void keel_delay_ms(uint32_t ms);
/* Wrap-safe bounded polling: true once timeout_ms elapsed since start_ms. */
static inline bool keel_tick_elapsed(uint32_t start_ms, uint32_t timeout_ms)
{
    return (uint32_t)(keel_tick_ms() - start_ms) >= timeout_ms;
}
#ifdef __cplusplus
}
#endif
#endif /* CORE_PORT_H */
