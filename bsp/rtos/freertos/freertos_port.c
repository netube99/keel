#include "bsp/keel_bsp.h"
#include "core/assert.h"
#include "core/port.h"
#include "core/types.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stddef.h>

KEEL_STATIC_ASSERT(1000u % (uint32_t)configTICK_RATE_HZ == 0u,
                   "configTICK_RATE_HZ must divide 1000 Hz for 32-bit ms conversion");

static StaticTask_t g_idle_task_tcb;
static StackType_t g_idle_task_stack[configMINIMAL_STACK_SIZE];

uint32_t keel_tick_ms(void)
{
    /* Before vTaskStartScheduler(), xTaskGetTickCountFromISR() validates AIRCR.PRIGROUP against
       uninitialized ulMaxPRIGROUPValue (0), tripping configASSERT on non-zero PRIGROUP setups. */
    if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
    {
        return 0u;
    }
    /* FromISR variant reads xTickCount under a critical section without blocking, so the
       timebase stays usable in ISRs and tasks once the scheduler is active. */
    return (uint32_t)xTaskGetTickCountFromISR() * (1000u / (uint32_t)configTICK_RATE_HZ);
}

void keel_delay_ms(uint32_t ms)
{
    /* Ceil to whole ticks with 32-bit arithmetic: pdMS_TO_TICKS uses 64-bit math in
       FreeRTOS and can under-delay for tick rates below 1000 Hz. */
    const uint32_t tick_ms = 1000u / (uint32_t)configTICK_RATE_HZ;
    const uint32_t ticks = (ms / tick_ms) + (((ms % tick_ms) != 0u) ? 1u : 0u);

    /* Contract: blocking RTOS APIs require a running (non-suspended) scheduler. */
    KEEL_ASSERT(xTaskGetSchedulerState() == taskSCHEDULER_RUNNING);
    vTaskDelay((TickType_t)ticks);
}

/* Reason: FreeRTOS static-allocation ABI hook symbol (fixed kernel name) */
/* NOLINTNEXTLINE(readability-identifier-naming) */
void vApplicationGetIdleTaskMemory(StaticTask_t **out_tcb_buf, StackType_t **out_stack_buf,
                                   configSTACK_DEPTH_TYPE *out_stack_size)
{
    *out_tcb_buf = &g_idle_task_tcb;
    *out_stack_buf = g_idle_task_stack;
    *out_stack_size = (configSTACK_DEPTH_TYPE)configMINIMAL_STACK_SIZE;
}

#if (configCHECK_FOR_STACK_OVERFLOW > 0)
/* Reason: FreeRTOS stack-overflow hook ABI name and non-const char * prototype */
/* NOLINTNEXTLINE(readability-identifier-naming) */
void vApplicationStackOverflowHook(TaskHandle_t task,
                                   char *task_name) /* NOLINT(readability-non-const-parameter) */
{
    KEEL_UNUSED(task);
    KEEL_UNUSED(task_name);
    keel_bsp_fatal(KEEL_ERR_NO_MEM);
}
#endif
