#ifndef CORE_OSAL_H
#define CORE_OSAL_H

#include <stddef.h>
#include <stdint.h>
#include "core/err.h"
#include "core/types.h"
#include "keel_osal_cfg.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define KEEL_OSAL_WAIT_FOREVER UINT32_MAX

typedef struct
{
    keel_osal_storage_word_t storage[KEEL_OSAL_MUTEX_STORAGE_WORDS];
    void *handle;
} keel_osal_mutex_t;

typedef struct
{
    keel_osal_storage_word_t storage[KEEL_OSAL_SEM_STORAGE_WORDS];
    void *handle;
} keel_osal_sem_t;

/**
 * @brief Enter a short, non-blocking critical section and return prior mask state.
 * @note  Concurrency: Nestable when paired with @ref keel_osal_irq_restore.
 * @note  ISR safety: ISR-safe on baremetal & RTOS ports.
 * @note  CONTRACT: NEVER call any OS/RTOS API (keel_osal_mutex_*, keel_osal_sem_*,
 *        keel_osal_delay_*, or FreeRTOS APIs) while inside a keel_osal_irq_save section.
 */
uint32_t keel_osal_irq_save(void);

/**
 * @brief Restore the interrupt/lock state previously returned by @ref keel_osal_irq_save.
 * @note  ISR safety: ISR-safe.
 */
void keel_osal_irq_restore(uint32_t state);

/**
 * @brief Return monotonic system uptime in milliseconds.
 * @note  Concurrency: Reentrant.
 * @note  ISR safety: ISR-safe.
 */
uint32_t keel_osal_get_tick_ms(void);

/**
 * @brief Sleep or delay the current execution context for at least @p ms milliseconds.
 * @note  Concurrency: Reentrant.
 * @note  ISR safety: NOT ISR-safe.
 */
void keel_osal_delay_ms(uint32_t ms);

/**
 * @brief Delay until @p *last_wake_ms + @p period_ms for drift-free periodic loops.
 * @param last_wake_ms Pointer to the previous wake timestamp (updated on return).
 * @param period_ms    Desired period in milliseconds.
 * @note  ISR safety: NOT ISR-safe.
 */
void keel_osal_delay_until(uint32_t *last_wake_ms, uint32_t period_ms);

/**
 * @brief Yield CPU / run idle hook (no-op or WFI on baremetal, taskYIELD on RTOS).
 * @note  ISR safety: NOT ISR-safe.
 */
void keel_osal_yield(void);

/**
 * @brief Initialize a statically allocated mutex.
 */
KEEL_NODISCARD keel_err_t keel_osal_mutex_init(keel_osal_mutex_t *mtx);

/**
 * @brief Acquire a mutex with bounded timeout (or KEEL_OSAL_WAIT_FOREVER).
 */
KEEL_NODISCARD keel_err_t keel_osal_mutex_lock(keel_osal_mutex_t *mtx, uint32_t timeout_ms);

/**
 * @brief Release a previously acquired mutex.
 * @note  Triggers KEEL_ASSERT on invalid handle or double/non-owner unlock.
 */
void keel_osal_mutex_unlock(keel_osal_mutex_t *mtx);

/**
 * @brief Initialize a statically allocated counting/binary semaphore.
 */
KEEL_NODISCARD keel_err_t keel_osal_sem_init(keel_osal_sem_t *sem, uint32_t initial_count,
                                             uint32_t max_count);

/**
 * @brief Acquire (decrement) a semaphore with bounded timeout.
 */
KEEL_NODISCARD keel_err_t keel_osal_sem_take(keel_osal_sem_t *sem, uint32_t timeout_ms);

/**
 * @brief Release (increment) a semaphore from task context.
 */
KEEL_NODISCARD keel_err_t keel_osal_sem_give(keel_osal_sem_t *sem);

/**
 * @brief Release (increment) a semaphore from ISR context (non-blocking).
 */
KEEL_NODISCARD keel_err_t keel_osal_sem_give_from_isr(keel_osal_sem_t *sem);

#ifdef __cplusplus
}
#endif

#endif /* CORE_OSAL_H */
