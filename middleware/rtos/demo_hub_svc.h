#ifndef MIDDLEWARE_RTOS_DEMO_HUB_SVC_H
#define MIDDLEWARE_RTOS_DEMO_HUB_SVC_H

#include <stdbool.h>
#include <stdint.h>

#include "core/err.h"
#include "core/types.h"
#include "middleware/demo_telemetry.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Zone B native FreeRTOS telemetry hub service (zero OSAL wrapper).
 *
 * Owns static FreeRTOS task, queue, and mutex primitives directly and wires the mutex
 * into the shared Zone A `demo_telemetry_t` instance. Runs on both F437 and Host POSIX.
 */
#define DEMO_HUB_QUEUE_LEN 8u
#define DEMO_HUB_TASK_STACK_WORDS 256u

typedef enum
{
    DEMO_HUB_EVT_SAMPLE = 0,
    DEMO_HUB_EVT_BUTTON = 1,
} demo_hub_evt_type_t;

typedef struct
{
    demo_hub_evt_type_t type;
    int16_t temp_deci_c;
    uint16_t vdd_mv;
    int16_t noise_deci_db;
} demo_hub_event_t;

typedef void (*demo_hub_on_event_fn_t)(const demo_hub_event_t *ev,
                                       const demo_telemetry_snapshot_t *snap, void *ctx);

typedef struct
{
    demo_telemetry_t *telem;
    demo_hub_on_event_fn_t on_event;
    void *on_event_ctx;
    StaticTask_t task_tcb;
    StackType_t task_stack[DEMO_HUB_TASK_STACK_WORDS];
    StaticQueue_t queue_buf;
    uint8_t queue_storage[DEMO_HUB_QUEUE_LEN * sizeof(demo_hub_event_t)] KEEL_ALIGNED(8);
    StaticSemaphore_t mutex_buf;
    TaskHandle_t task_handle;
    QueueHandle_t queue_handle;
    SemaphoreHandle_t mutex_handle;
    uint32_t button_presses;
    uint32_t dropped_events;
} demo_hub_svc_t;

KEEL_NODISCARD keel_err_t demo_hub_svc_start(demo_hub_svc_t *svc, demo_telemetry_t *telem,
                                             UBaseType_t priority, demo_hub_on_event_fn_t on_event,
                                             void *on_event_ctx);

KEEL_NODISCARD keel_err_t demo_hub_svc_post(demo_hub_svc_t *svc, const demo_hub_event_t *ev,
                                            uint32_t timeout_ms);

void demo_hub_svc_post_from_isr(demo_hub_svc_t *svc, const demo_hub_event_t *ev,
                                BaseType_t *higher_prio_woken);

#ifdef __cplusplus
}
#endif

#endif /* MIDDLEWARE_RTOS_DEMO_HUB_SVC_H */
