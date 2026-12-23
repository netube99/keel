#include "middleware/rtos/demo_hub_svc.h"

#include <string.h>

#define DEMO_HUB_MUTEX_TIMEOUT_MS 100u

static bool hub_telem_lock(void *ctx)
{
    return xSemaphoreTake((SemaphoreHandle_t)ctx, pdMS_TO_TICKS(DEMO_HUB_MUTEX_TIMEOUT_MS)) ==
           pdTRUE;
}

static void hub_telem_unlock(void *ctx)
{
    (void)xSemaphoreGive((SemaphoreHandle_t)ctx);
}

static void hub_svc_task(void *arg)
{
    demo_hub_svc_t *svc = (demo_hub_svc_t *)arg;

    for (;;)
    {
        demo_hub_event_t ev;

        if (xQueueReceive(svc->queue_handle, &ev, portMAX_DELAY) != pdTRUE)
        {
            continue;
        }

        if (ev.type == DEMO_HUB_EVT_SAMPLE)
        {
            if (demo_telemetry_record(svc->telem, ev.temp_deci_c, ev.vdd_mv, ev.noise_deci_db,
                                      DEMO_TELEM_FLAG_RTOS_HUB) != KEEL_OK)
            {
                svc->dropped_events++;
            }
        }
        else if (ev.type == DEMO_HUB_EVT_BUTTON)
        {
            svc->button_presses++;
        }

        if (svc->on_event != NULL)
        {
            demo_telemetry_snapshot_t snap;

            if (demo_telemetry_snapshot(svc->telem, &snap, NULL, 0u) == KEEL_OK)
            {
                svc->on_event(&ev, &snap, svc->on_event_ctx);
            }
        }
    }
}

keel_err_t demo_hub_svc_start(demo_hub_svc_t *svc, demo_telemetry_t *telem, UBaseType_t priority,
                              demo_hub_on_event_fn_t on_event, void *on_event_ctx)
{
    if ((svc == NULL) || (telem == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    (void)memset(svc, 0, sizeof(*svc));
    svc->telem = telem;
    svc->on_event = on_event;
    svc->on_event_ctx = on_event_ctx;

    svc->mutex_handle = xSemaphoreCreateMutexStatic(&svc->mutex_buf);
    svc->queue_handle = xQueueCreateStatic(DEMO_HUB_QUEUE_LEN, sizeof(demo_hub_event_t),
                                           svc->queue_storage, &svc->queue_buf);
    if ((svc->mutex_handle == NULL) || (svc->queue_handle == NULL))
    {
        return KEEL_ERR_NO_MEM;
    }

    /* Wire native FreeRTOS mutex into Zone A telemetry without any OSAL wrapper. */
    demo_telemetry_set_lock(svc->telem, hub_telem_lock, hub_telem_unlock, svc->mutex_handle);

    svc->task_handle = xTaskCreateStatic(hub_svc_task, "hub_svc", DEMO_HUB_TASK_STACK_WORDS, svc,
                                         priority, svc->task_stack, &svc->task_tcb);
    if (svc->task_handle == NULL)
    {
        return KEEL_ERR_NO_MEM;
    }
    return KEEL_OK;
}

keel_err_t demo_hub_svc_post(demo_hub_svc_t *svc, const demo_hub_event_t *ev, uint32_t timeout_ms)
{
    if ((svc == NULL) || (ev == NULL) || (svc->queue_handle == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (xQueueSend(svc->queue_handle, ev, pdMS_TO_TICKS(timeout_ms)) != pdTRUE)
    {
        svc->dropped_events++;
        return KEEL_ERR_FULL;
    }
    return KEEL_OK;
}

void demo_hub_svc_post_from_isr(demo_hub_svc_t *svc, const demo_hub_event_t *ev,
                                BaseType_t *higher_prio_woken)
{
    if ((svc == NULL) || (ev == NULL) || (svc->queue_handle == NULL))
    {
        return;
    }
    if (xQueueSendFromISR(svc->queue_handle, ev, higher_prio_woken) != pdTRUE)
    {
        svc->dropped_events++;
    }
}
