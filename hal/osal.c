#include "hal/osal.h"
#include "hal/osal_port.h"
#include "hal/time.h"
#include "core/assert.h"

#include <stddef.h>

typedef struct
{
    uint32_t count;
    uint32_t max_count;
} baremetal_sem_t;

CORE_STATIC_ASSERT(sizeof(baremetal_sem_t) <=
                       sizeof(((osal_sem_t *)0)->storage),
                   "baremetal_sem_t exceeds osal_sem_t storage");

uint32_t osal_irq_save(void)
{
    return osal_port_irq_save();
}

void osal_irq_restore(uint32_t state)
{
    osal_port_irq_restore(state);
}

uint32_t osal_get_tick_ms(void)
{
    return hal_time_get_ms();
}

void osal_delay_ms(uint32_t ms)
{
    hal_time_delay_ms(ms);
}

void osal_delay_until(uint32_t *last_wake_ms, uint32_t period_ms)
{
    uint32_t now = 0u;
    uint32_t elapsed = 0u;

    if ((last_wake_ms == NULL) || (period_ms == 0u))
    {
        return;
    }

    now = hal_time_get_ms();
    elapsed = (uint32_t)(now - *last_wake_ms);

    if (elapsed < period_ms)
    {
        hal_time_delay_ms(period_ms - elapsed);
        *last_wake_ms += period_ms;
    }
    else
    {
        *last_wake_ms = now;
    }
}

void osal_yield(void)
{
    osal_port_idle();
}

keel_err_t osal_mutex_init(osal_mutex_t *mtx)
{
    if (mtx == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    mtx->storage[0] = 0u;
    mtx->handle = mtx;
    return KEEL_OK;
}

keel_err_t osal_mutex_lock(osal_mutex_t *mtx, uint32_t timeout_ms)
{
    UNUSED(timeout_ms);

    if ((mtx == NULL) || (mtx->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (mtx->storage[0] != 0u)
    {
        return KEEL_ERR_TIMEOUT;
    }

    mtx->storage[0] = 1u;
    return KEEL_OK;
}

void osal_mutex_unlock(osal_mutex_t *mtx)
{
    CORE_ASSERT((mtx != NULL) && (mtx->handle != NULL) &&
                (mtx->storage[0] != 0u));
    mtx->storage[0] = 0u;
}

keel_err_t osal_sem_init(osal_sem_t *sem, uint32_t initial_count,
                         uint32_t max_count)
{
    baremetal_sem_t *bs = NULL;

    if ((sem == NULL) || (max_count == 0u) || (initial_count > max_count))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    bs = (baremetal_sem_t *)(void *)sem->storage;
    bs->count = initial_count;
    bs->max_count = max_count;
    sem->handle = bs;
    return KEEL_OK;
}

keel_err_t osal_sem_take(osal_sem_t *sem, uint32_t timeout_ms)
{
    baremetal_sem_t *bs = NULL;
    uint32_t start_ms = 0u;

    if ((sem == NULL) || (sem->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    bs = (baremetal_sem_t *)sem->handle;
    start_ms = hal_time_get_ms();

    for (;;)
    {
        uint32_t irq_state = osal_irq_save();
        if (bs->count > 0u)
        {
            bs->count--;
            osal_irq_restore(irq_state);
            return KEEL_OK;
        }
        osal_irq_restore(irq_state);

        if ((timeout_ms == 0u) ||
            ((timeout_ms != OSAL_WAIT_FOREVER) &&
             ((uint32_t)(hal_time_get_ms() - start_ms) >= timeout_ms)))
        {
            return KEEL_ERR_TIMEOUT;
        }

        osal_port_idle();
    }
}

keel_err_t osal_sem_give(osal_sem_t *sem)
{
    baremetal_sem_t *bs = NULL;
    uint32_t irq_state = 0u;

    if ((sem == NULL) || (sem->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    bs = (baremetal_sem_t *)sem->handle;
    irq_state = osal_irq_save();
    if (bs->count >= bs->max_count)
    {
        osal_irq_restore(irq_state);
        return KEEL_ERR_NO_MEM;
    }
    bs->count++;
    osal_irq_restore(irq_state);
    return KEEL_OK;
}

keel_err_t osal_sem_give_from_isr(osal_sem_t *sem)
{
    return osal_sem_give(sem);
}
