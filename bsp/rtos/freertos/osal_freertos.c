#include "core/osal.h"
#include "core/keel_osal_port.h"
#include "bsp/keel_bsp.h"
#include "core/assert.h"
#include "core/types.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <stdatomic.h>
#include <stddef.h>

KEEL_STATIC_ASSERT(sizeof(StaticSemaphore_t) <= sizeof(((keel_osal_mutex_t *)0)->storage),
                   "StaticSemaphore_t exceeds keel_osal_mutex_t storage");
KEEL_STATIC_ASSERT(sizeof(StaticSemaphore_t) <= sizeof(((keel_osal_sem_t *)0)->storage),
                   "StaticSemaphore_t exceeds keel_osal_sem_t storage");
KEEL_STATIC_ASSERT(configTICK_RATE_HZ == 1000, "osal_freertos requires configTICK_RATE_HZ == 1000");

#ifdef KEEL_FREERTOS_PORT_CORTEX_M
#ifdef KEEL_FREERTOS_SYSTICK_IS_CMSIS
extern void SysTick_Handler(void); /* NOLINT(readability-identifier-naming) */
#else
extern void xPortSysTickHandler(void); /* NOLINT(readability-identifier-naming) */
#endif
void keel_osal_freertos_systick_hook(void);
#endif

static StaticTask_t g_idle_task_tcb;
static StackType_t g_idle_task_stack[configMINIMAL_STACK_SIZE];
#if (configUSE_TIMERS == 1)
static StaticTask_t g_timer_task_tcb;
static StackType_t g_timer_task_stack[configTIMER_TASK_STACK_DEPTH];
#endif
static _Atomic uint32_t g_tick_offset_latched = 0u;
static uint32_t g_tick_offset_ms = 0u;

static bool osal_is_inside_isr(void)
{
#if defined(KEEL_FREERTOS_PORT_CORTEX_M) || defined(xPortIsInsideInterrupt)
    return (xPortIsInsideInterrupt() == pdTRUE);
#elif defined(KEEL_FREERTOS_IS_INSIDE_ISR)
    return (KEEL_FREERTOS_IS_INSIDE_ISR() != 0);
#else
    return false;
#endif
}

static TickType_t osal_ms_to_ticks(uint32_t timeout_ms)
{
    if (timeout_ms == KEEL_OSAL_WAIT_FOREVER)
    {
        return portMAX_DELAY;
    }
    return pdMS_TO_TICKS(timeout_ms);
}

uint32_t keel_osal_irq_save(void)
{
#if defined(configNUMBER_OF_CORES) && (configNUMBER_OF_CORES > 1)
    return (uint32_t)taskENTER_CRITICAL_FROM_ISR();
#else
    return (uint32_t)portSET_INTERRUPT_MASK_FROM_ISR();
#endif
}

void keel_osal_irq_restore(uint32_t state)
{
#if defined(configNUMBER_OF_CORES) && (configNUMBER_OF_CORES > 1)
    taskEXIT_CRITICAL_FROM_ISR((UBaseType_t)state);
#else
    portCLEAR_INTERRUPT_MASK_FROM_ISR(state);
#endif
}

uint32_t keel_osal_get_tick_ms(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        TickType_t rtos_ticks = 0u;

        if (atomic_load_explicit(&g_tick_offset_latched, memory_order_acquire) == 0u)
        {
            uint32_t irq_state = keel_osal_irq_save();
            if (atomic_load_explicit(&g_tick_offset_latched, memory_order_relaxed) == 0u)
            {
                uint32_t port_ms = keel_osal_port_tick_ms();
                TickType_t latch_ticks = xTaskGetTickCountFromISR();
                g_tick_offset_ms = (uint32_t)(port_ms - (uint32_t)latch_ticks);
                atomic_store_explicit(&g_tick_offset_latched, 1u, memory_order_release);
            }
            keel_osal_irq_restore(irq_state);
        }
        rtos_ticks = osal_is_inside_isr() ? xTaskGetTickCountFromISR() : xTaskGetTickCount();
        return (uint32_t)(g_tick_offset_ms + (uint32_t)rtos_ticks);
    }
    return keel_osal_port_tick_ms();
}

void keel_osal_delay_ms(uint32_t ms)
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

    keel_osal_port_delay_ms(ms);
}

void keel_osal_delay_until(uint32_t *last_wake_ms, uint32_t period_ms)
{
    if ((last_wake_ms == NULL) || (period_ms == 0u))
    {
        return;
    }

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        TickType_t wake = 0u;

        (void)keel_osal_get_tick_ms();
        wake = (TickType_t)(*last_wake_ms - g_tick_offset_ms);
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(period_ms));
        *last_wake_ms = (uint32_t)(g_tick_offset_ms + (uint32_t)wake);
        return;
    }

    {
        uint32_t now = keel_osal_port_tick_ms();
        uint32_t elapsed = (uint32_t)(now - *last_wake_ms);
        if (elapsed < period_ms)
        {
            while ((uint32_t)(keel_osal_port_tick_ms() - *last_wake_ms) < period_ms)
            {
                keel_osal_port_idle();
            }
            *last_wake_ms += period_ms;
        }
        else
        {
            *last_wake_ms = now;
        }
    }
}

void keel_osal_yield(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        taskYIELD();
        return;
    }

    keel_osal_port_idle();
}

keel_err_t keel_osal_mutex_init(keel_osal_mutex_t *mtx)
{
    SemaphoreHandle_t handle = NULL;
    bool pre_sched = false;
    uint32_t irq_state = 0u;

    if (mtx == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    pre_sched = (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED);
    if (pre_sched)
    {
        irq_state = keel_osal_irq_save();
    }
    handle = xSemaphoreCreateMutexStatic((StaticSemaphore_t *)(void *)mtx->storage);
    if (pre_sched)
    {
        keel_osal_irq_restore(irq_state);
    }
    if (handle == NULL)
    {
        return KEEL_ERR_FAIL;
    }

    mtx->handle = handle;
    return KEEL_OK;
}

keel_err_t keel_osal_mutex_lock(keel_osal_mutex_t *mtx, uint32_t timeout_ms)
{
    TickType_t ticks = 0u;
    bool pre_sched = false;
    uint32_t irq_state = 0u;
    BaseType_t taken = pdFALSE;

    if ((mtx == NULL) || (mtx->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    pre_sched = (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED);
    if (!pre_sched)
    {
        ticks = osal_ms_to_ticks(timeout_ms);
    }
    else
    {
        irq_state = keel_osal_irq_save();
    }

    taken = xSemaphoreTake((SemaphoreHandle_t)mtx->handle, ticks);
    if (pre_sched)
    {
        keel_osal_irq_restore(irq_state);
    }

    if (taken != pdTRUE)
    {
        return KEEL_ERR_TIMEOUT;
    }

    return KEEL_OK;
}

void keel_osal_mutex_unlock(keel_osal_mutex_t *mtx)
{
    bool pre_sched = false;
    uint32_t irq_state = 0u;
    BaseType_t given = pdFALSE;

    KEEL_ASSERT((mtx != NULL) && (mtx->handle != NULL));

    pre_sched = (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED);
    if (pre_sched)
    {
        irq_state = keel_osal_irq_save();
    }
    given = xSemaphoreGive((SemaphoreHandle_t)mtx->handle);
    if (pre_sched)
    {
        keel_osal_irq_restore(irq_state);
    }
    KEEL_ASSERT(given == pdTRUE);
}

keel_err_t keel_osal_sem_init(keel_osal_sem_t *sem, uint32_t initial_count, uint32_t max_count)
{
    SemaphoreHandle_t handle = NULL;
    bool pre_sched = false;
    uint32_t irq_state = 0u;

    if ((sem == NULL) || (max_count == 0u) || (initial_count > max_count))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    pre_sched = (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED);
    if (pre_sched)
    {
        irq_state = keel_osal_irq_save();
    }
    handle = xSemaphoreCreateCountingStatic((UBaseType_t)max_count, (UBaseType_t)initial_count,
                                            (StaticSemaphore_t *)(void *)sem->storage);
    if (pre_sched)
    {
        keel_osal_irq_restore(irq_state);
    }
    if (handle == NULL)
    {
        return KEEL_ERR_FAIL;
    }

    sem->handle = handle;
    return KEEL_OK;
}

keel_err_t keel_osal_sem_take(keel_osal_sem_t *sem, uint32_t timeout_ms)
{
    TickType_t ticks = 0u;
    SemaphoreHandle_t handle = NULL;

    if ((sem == NULL) || (sem->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    handle = (SemaphoreHandle_t)sem->handle;

    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
    {
        ticks = osal_ms_to_ticks(timeout_ms);
        if (xSemaphoreTake(handle, ticks) != pdTRUE)
        {
            return KEEL_ERR_TIMEOUT;
        }
        return KEEL_OK;
    }

    /* Pre-scheduler: poll + IRQ-masked WFI so DMA/IRQ init works before scheduler starts */
    {
        uint32_t start_ms = keel_osal_port_tick_ms();
        for (;;)
        {
            uint32_t irq_state = 0u;

            /* Use FromISR variant so pre-scheduler ulCriticalNesting does not leave IRQs masked */
            if (xSemaphoreTakeFromISR(handle, NULL) == pdTRUE)
            {
                return KEEL_OK;
            }

            irq_state = keel_osal_port_irq_save();
            if (uxSemaphoreGetCountFromISR(handle) > 0u)
            {
                keel_osal_port_irq_restore(irq_state);
                continue;
            }

            if ((timeout_ms == 0u) ||
                ((timeout_ms != KEEL_OSAL_WAIT_FOREVER) &&
                 ((uint32_t)(keel_osal_port_tick_ms() - start_ms) >= timeout_ms)))
            {
                keel_osal_port_irq_restore(irq_state);
                return KEEL_ERR_TIMEOUT;
            }

            keel_osal_port_wfi_from_irq_disabled(irq_state);
        }
    }
}

keel_err_t keel_osal_sem_give(keel_osal_sem_t *sem)
{
    BaseType_t given = pdFALSE;

    if ((sem == NULL) || (sem->handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
    {
        given = xSemaphoreGiveFromISR((SemaphoreHandle_t)sem->handle, NULL);
    }
    else
    {
        given = xSemaphoreGive((SemaphoreHandle_t)sem->handle);
    }

    if (given != pdTRUE)
    {
        return KEEL_ERR_NO_MEM;
    }

    return KEEL_OK;
}

keel_err_t keel_osal_sem_give_from_isr(keel_osal_sem_t *sem)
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

#ifdef KEEL_FREERTOS_PORT_CORTEX_M
void keel_osal_freertos_systick_hook(void)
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

void vApplicationGetIdleTaskMemory(StaticTask_t **out_tcb_buf, StackType_t **out_stack_buf,
                                   configSTACK_DEPTH_TYPE *out_stack_size)
{
    *out_tcb_buf = &g_idle_task_tcb;
    *out_stack_buf = g_idle_task_stack;
    *out_stack_size = (configSTACK_DEPTH_TYPE)configMINIMAL_STACK_SIZE;
}

#if (configUSE_TIMERS == 1)
void vApplicationGetTimerTaskMemory(StaticTask_t **out_tcb_buf, StackType_t **out_stack_buf,
                                    configSTACK_DEPTH_TYPE *out_stack_size)
{
    *out_tcb_buf = &g_timer_task_tcb;
    *out_stack_buf = g_timer_task_stack;
    *out_stack_size = (configSTACK_DEPTH_TYPE)configTIMER_TASK_STACK_DEPTH;
}
#endif

#if (configCHECK_FOR_STACK_OVERFLOW > 0)
/* Reason: FreeRTOS prototype requires non-const char * */
void vApplicationStackOverflowHook(TaskHandle_t task,
                                   char *task_name) /* NOLINT(readability-non-const-parameter) */
{
    KEEL_UNUSED(task);
    KEEL_UNUSED(task_name);
    keel_bsp_fatal(KEEL_ERR_NO_MEM);
}
#endif
