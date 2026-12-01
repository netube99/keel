#include "hal/osal.h"
#include "hal/osal_port.h"
#include "hal/time.h"
#include "bsp/bsp.h"
#include "core/assert.h"
#include "core/types.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include <stddef.h>

CORE_STATIC_ASSERT(sizeof(StaticTask_t) <= sizeof(((osal_task_t *)0)->storage),
                   "StaticTask_t exceeds osal_task_t storage");
CORE_STATIC_ASSERT(sizeof(StaticSemaphore_t) <=
                       sizeof(((osal_mutex_t *)0)->storage),
                   "StaticSemaphore_t exceeds osal_mutex_t storage");
CORE_STATIC_ASSERT(sizeof(StaticSemaphore_t) <=
                       sizeof(((osal_sem_t *)0)->storage),
                   "StaticSemaphore_t exceeds osal_sem_t storage");
CORE_STATIC_ASSERT(sizeof(StaticQueue_t) <=
                       sizeof(((osal_queue_t *)0)->storage),
                   "StaticQueue_t exceeds osal_queue_t storage");
CORE_STATIC_ASSERT(sizeof(osal_stack_t) == sizeof(StackType_t),
                   "osal_stack_t must match FreeRTOS StackType_t");

#ifdef KEEL_FREERTOS_PORT_CORTEX_M
#ifdef KEEL_FREERTOS_SYSTICK_IS_CMSIS
extern void SysTick_Handler(void); /* NOLINT(readability-identifier-naming) */
#else
extern void
xPortSysTickHandler(void); /* NOLINT(readability-identifier-naming) */
#endif
void osal_freertos_systick_hook(void);
#endif

static StaticTask_t g_idle_task_tcb;
static StackType_t g_idle_task_stack[configMINIMAL_STACK_SIZE];

static TickType_t osal_ms_to_ticks(uint32_t timeout_ms)
{
    if (timeout_ms == OSAL_WAIT_FOREVER)
    {
        return portMAX_DELAY;
    }
    return pdMS_TO_TICKS(timeout_ms);
}

bool osal_has_multitask(void)
{
    return true;
}

uint32_t osal_irq_save(void)
{
    return (uint32_t)portSET_INTERRUPT_MASK_FROM_ISR();
}

void osal_irq_restore(uint32_t state)
{
    portCLEAR_INTERRUPT_MASK_FROM_ISR(state);
}

uint32_t osal_get_tick_ms(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        return (uint32_t)xTaskGetTickCount();
    }
    return hal_time_get_ms();
}

void osal_delay_ms(uint32_t ms)
{
    if (ms == 0u)
    {
        return;
    }

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        vTaskDelay(pdMS_TO_TICKS(ms));
        return;
    }

    hal_time_delay_ms(ms);
}

void osal_delay_until(uint32_t *last_wake_ms, uint32_t period_ms)
{
    if ((last_wake_ms == NULL) || (period_ms == 0u))
    {
        return;
    }

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        TickType_t wake = (TickType_t)(*last_wake_ms);
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(period_ms));
        *last_wake_ms = (uint32_t)wake;
        return;
    }

    {
        uint32_t now = hal_time_get_ms();
        uint32_t elapsed = (uint32_t)(now - *last_wake_ms);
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
}

void osal_yield(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        taskYIELD();
        return;
    }

    osal_port_idle();
}

keel_err_t osal_task_create(osal_task_t *task, const osal_task_cfg_t *cfg)
{
    TaskHandle_t handle = NULL;

    if ((task == NULL) || (cfg == NULL) || (cfg->entry == NULL) ||
        (cfg->stack_buf == NULL) || (cfg->stack_words == 0u) ||
        (cfg->name == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if ((UBaseType_t)cfg->priority >= (UBaseType_t)configMAX_PRIORITIES)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    handle = xTaskCreateStatic(
        cfg->entry, cfg->name, (configSTACK_DEPTH_TYPE)cfg->stack_words,
        cfg->arg, (UBaseType_t)cfg->priority, (StackType_t *)cfg->stack_buf,
        (StaticTask_t *)(void *)task->storage);
    if (handle == NULL)
    {
        return KEEL_ERR_FAIL;
    }

    task->handle = handle;
    return KEEL_OK;
}

keel_err_t osal_start_scheduler(void)
{
    vTaskStartScheduler();
    return KEEL_OK;
}

void osal_stop_scheduler(void)
{
#ifdef KEEL_FREERTOS_PORT_POSIX
    vTaskEndScheduler();
#endif
}

keel_err_t osal_mutex_init(osal_mutex_t *mtx)
{
    SemaphoreHandle_t handle = NULL;

    if (mtx == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    handle =
        xSemaphoreCreateMutexStatic((StaticSemaphore_t *)(void *)mtx->storage);
    if (handle == NULL)
    {
        return KEEL_ERR_FAIL;
    }

    mtx->handle = handle;
    return KEEL_OK;
}

keel_err_t osal_mutex_lock(osal_mutex_t *mtx, uint32_t timeout_ms)
{
    TickType_t ticks = 0u;

    if ((mtx == NULL) || (mtx->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        ticks = osal_ms_to_ticks(timeout_ms);
    }

    if (xSemaphoreTake((SemaphoreHandle_t)mtx->handle, ticks) != pdTRUE)
    {
        return KEEL_ERR_TIMEOUT;
    }

    return KEEL_OK;
}

void osal_mutex_unlock(osal_mutex_t *mtx)
{
    CORE_ASSERT((mtx != NULL) && (mtx->handle != NULL));
    CORE_ASSERT(xSemaphoreGive((SemaphoreHandle_t)mtx->handle) == pdTRUE);
}

keel_err_t osal_sem_init(osal_sem_t *sem, uint32_t initial_count,
                         uint32_t max_count)
{
    SemaphoreHandle_t handle = NULL;

    if ((sem == NULL) || (max_count == 0u) || (initial_count > max_count))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    handle = xSemaphoreCreateCountingStatic(
        (UBaseType_t)max_count, (UBaseType_t)initial_count,
        (StaticSemaphore_t *)(void *)sem->storage);
    if (handle == NULL)
    {
        return KEEL_ERR_FAIL;
    }

    sem->handle = handle;
    return KEEL_OK;
}

keel_err_t osal_sem_take(osal_sem_t *sem, uint32_t timeout_ms)
{
    TickType_t ticks = 0u;

    if ((sem == NULL) || (sem->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        ticks = osal_ms_to_ticks(timeout_ms);
    }

    if (xSemaphoreTake((SemaphoreHandle_t)sem->handle, ticks) != pdTRUE)
    {
        return KEEL_ERR_TIMEOUT;
    }

    return KEEL_OK;
}

keel_err_t osal_sem_give(osal_sem_t *sem)
{
    if ((sem == NULL) || (sem->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (xSemaphoreGive((SemaphoreHandle_t)sem->handle) != pdTRUE)
    {
        return KEEL_ERR_NO_MEM;
    }

    return KEEL_OK;
}

keel_err_t osal_sem_give_from_isr(osal_sem_t *sem)
{
    BaseType_t woken = pdFALSE;

    if ((sem == NULL) || (sem->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (xSemaphoreGiveFromISR((SemaphoreHandle_t)sem->handle, &woken) != pdTRUE)
    {
        return KEEL_ERR_NO_MEM;
    }

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        portYIELD_FROM_ISR(woken);
    }
    return KEEL_OK;
}

keel_err_t osal_queue_init(osal_queue_t *q, void *item_buf, size_t item_size,
                           size_t capacity)
{
    QueueHandle_t handle = NULL;

    if ((q == NULL) || (item_buf == NULL) || (item_size == 0u) ||
        (capacity == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    handle = xQueueCreateStatic((UBaseType_t)capacity, (UBaseType_t)item_size,
                                (uint8_t *)item_buf,
                                (StaticQueue_t *)(void *)q->storage);
    if (handle == NULL)
    {
        return KEEL_ERR_FAIL;
    }

    q->handle = handle;
    return KEEL_OK;
}

keel_err_t osal_queue_send(osal_queue_t *q, const void *item,
                           uint32_t timeout_ms)
{
    if ((q == NULL) || (q->handle == NULL) || (item == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (xQueueSend((QueueHandle_t)q->handle, item,
                   osal_ms_to_ticks(timeout_ms)) != pdTRUE)
    {
        return KEEL_ERR_TIMEOUT;
    }

    return KEEL_OK;
}

keel_err_t osal_queue_send_from_isr(osal_queue_t *q, const void *item)
{
    BaseType_t woken = pdFALSE;

    if ((q == NULL) || (q->handle == NULL) || (item == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (xQueueSendFromISR((QueueHandle_t)q->handle, item, &woken) != pdTRUE)
    {
        return KEEL_ERR_TIMEOUT;
    }

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        portYIELD_FROM_ISR(woken);
    }
    return KEEL_OK;
}

keel_err_t osal_queue_recv(osal_queue_t *q, void *out_item, uint32_t timeout_ms)
{
    if ((q == NULL) || (q->handle == NULL) || (out_item == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (xQueueReceive((QueueHandle_t)q->handle, out_item,
                      osal_ms_to_ticks(timeout_ms)) != pdTRUE)
    {
        return KEEL_ERR_TIMEOUT;
    }

    return KEEL_OK;
}

#ifdef KEEL_FREERTOS_PORT_CORTEX_M
void osal_freertos_systick_hook(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
#ifdef KEEL_FREERTOS_SYSTICK_IS_CMSIS
        SysTick_Handler();
#else
        xPortSysTickHandler();
#endif
    }
}
#endif

void vApplicationGetIdleTaskMemory(StaticTask_t **out_tcb_buf,
                                   StackType_t **out_stack_buf,
                                   configSTACK_DEPTH_TYPE *out_stack_size)
{
    *out_tcb_buf = &g_idle_task_tcb;
    *out_stack_buf = g_idle_task_stack;
    *out_stack_size = (configSTACK_DEPTH_TYPE)configMINIMAL_STACK_SIZE;
}

#if (configCHECK_FOR_STACK_OVERFLOW > 0)
/* Reason: FreeRTOS prototype requires non-const char * */
void vApplicationStackOverflowHook(
    TaskHandle_t task,
    char *task_name) /* NOLINT(readability-non-const-parameter) */
{
    UNUSED(task);
    UNUSED(task_name);
    bsp_fatal(KEEL_ERR_NO_MEM);
}
#endif
