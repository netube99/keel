#include "hal/osal.h"
#include "hal/osal_port.h"
#include "hal/time.h"
#include "core/assert.h"

#include <stddef.h>
#include <string.h>

typedef struct
{
    uint8_t *buf;
    size_t item_size;
    size_t capacity;
    size_t head;
    size_t tail;
    size_t count;
} baremetal_queue_t;

typedef struct
{
    uint32_t count;
    uint32_t max_count;
} baremetal_sem_t;

CORE_STATIC_ASSERT(sizeof(baremetal_sem_t) <=
                       sizeof(((osal_sem_t *)0)->storage),
                   "baremetal_sem_t exceeds osal_sem_t storage");
CORE_STATIC_ASSERT(sizeof(baremetal_queue_t) <=
                       sizeof(((osal_queue_t *)0)->storage),
                   "baremetal_queue_t exceeds osal_queue_t storage");

bool osal_has_multitask(void)
{
    return false;
}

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

keel_err_t osal_task_create(osal_task_t *task, const osal_task_cfg_t *cfg)
{
    UNUSED(task);
    UNUSED(cfg);
    return KEEL_ERR_NOT_SUPPORTED;
}

keel_err_t osal_start_scheduler(void)
{
    return KEEL_ERR_NOT_SUPPORTED;
}

void osal_stop_scheduler(void)
{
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
    uint32_t irq = 0u;

    UNUSED(timeout_ms);

    if ((sem == NULL) || (sem->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    bs = (baremetal_sem_t *)sem->handle;
    irq = osal_port_irq_save();
    if (bs->count == 0u)
    {
        osal_port_irq_restore(irq);
        return KEEL_ERR_TIMEOUT;
    }

    bs->count--;
    osal_port_irq_restore(irq);
    return KEEL_OK;
}

keel_err_t osal_sem_give(osal_sem_t *sem)
{
    baremetal_sem_t *bs = NULL;
    uint32_t irq = 0u;

    if ((sem == NULL) || (sem->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    bs = (baremetal_sem_t *)sem->handle;
    irq = osal_port_irq_save();
    if (bs->count >= bs->max_count)
    {
        osal_port_irq_restore(irq);
        return KEEL_ERR_NO_MEM;
    }

    bs->count++;
    osal_port_irq_restore(irq);
    return KEEL_OK;
}

keel_err_t osal_sem_give_from_isr(osal_sem_t *sem)
{
    return osal_sem_give(sem);
}

keel_err_t osal_queue_init(osal_queue_t *q, void *item_buf, size_t item_size,
                           size_t capacity)
{
    baremetal_queue_t *bq = NULL;

    if ((q == NULL) || (item_buf == NULL) || (item_size == 0u) ||
        (capacity == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    bq = (baremetal_queue_t *)(void *)q->storage;
    bq->buf = (uint8_t *)item_buf;
    bq->item_size = item_size;
    bq->capacity = capacity;
    bq->head = 0u;
    bq->tail = 0u;
    bq->count = 0u;
    q->handle = bq;
    return KEEL_OK;
}

keel_err_t osal_queue_send(osal_queue_t *q, const void *item,
                           uint32_t timeout_ms)
{
    baremetal_queue_t *bq = NULL;
    uint32_t irq = 0u;

    UNUSED(timeout_ms);

    if ((q == NULL) || (q->handle == NULL) || (item == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    bq = (baremetal_queue_t *)q->handle;
    irq = osal_port_irq_save();
    if (bq->count >= bq->capacity)
    {
        osal_port_irq_restore(irq);
        return KEEL_ERR_TIMEOUT;
    }

    memcpy(&bq->buf[bq->head * bq->item_size], item, bq->item_size);
    bq->head = (bq->head + 1u) % bq->capacity;
    bq->count++;
    osal_port_irq_restore(irq);
    return KEEL_OK;
}

keel_err_t osal_queue_send_from_isr(osal_queue_t *q, const void *item)
{
    return osal_queue_send(q, item, 0u);
}

keel_err_t osal_queue_recv(osal_queue_t *q, void *out_item, uint32_t timeout_ms)
{
    baremetal_queue_t *bq = NULL;
    uint32_t irq = 0u;

    UNUSED(timeout_ms);

    if ((q == NULL) || (q->handle == NULL) || (out_item == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    bq = (baremetal_queue_t *)q->handle;
    irq = osal_port_irq_save();
    if (bq->count == 0u)
    {
        osal_port_irq_restore(irq);
        return KEEL_ERR_TIMEOUT;
    }

    memcpy(out_item, &bq->buf[bq->tail * bq->item_size], bq->item_size);
    bq->tail = (bq->tail + 1u) % bq->capacity;
    bq->count--;
    osal_port_irq_restore(irq);
    return KEEL_OK;
}
