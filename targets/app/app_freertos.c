#include "bsp/bsp.h"
#include "core/entry.h"
#include "core/err.h"
#include "core/log.h"
#include "core/osal.h"
#include "core/types.h"
#include "drivers/led.h"
#include "middleware/kv.h"
#include "targets/app/app_common.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include <stdbool.h>
#include <stddef.h>

#define APP_HEARTBEAT_PERIOD_MS 500u
#define APP_WORKER_PERIOD_MS 200u
#define APP_MUTEX_TIMEOUT_MS 100u

#define APP_KV_CAPACITY 4u
#define APP_KV_KEY_HB_PERIOD "hb_ms"
#define APP_KV_KEY_WORKER_TICKS "w_ticks"

#define APP_EVENT_QUEUE_LEN 4u

#ifdef KEEL_FREERTOS_PORT_POSIX
#define APP_TASK_STACK_WORDS 256u
#else
#define APP_TASK_STACK_WORDS 128u
#endif

typedef struct
{
    uint32_t seq;
    uint32_t uptime_ms;
    uint32_t worker_ticks;
} app_hb_event_t;

static kv_store_t g_kv;
static kv_slot_t g_kv_slots[APP_KV_CAPACITY];

static osal_mutex_t g_log_mtx;
static StaticQueue_t g_event_q_buf;
static QueueHandle_t g_event_q = NULL;
static uint8_t g_event_q_storage[APP_EVENT_QUEUE_LEN * sizeof(app_hb_event_t)];

static StaticTask_t g_worker_tcb;
static StaticTask_t g_hb_tcb;
static StaticTask_t g_telemetry_tcb;
static StackType_t g_worker_stack[APP_TASK_STACK_WORDS];
static StackType_t g_hb_stack[APP_TASK_STACK_WORDS];
static StackType_t g_telemetry_stack[APP_TASK_STACK_WORDS];

static drv_led_t *g_hb_led = NULL;
#ifdef KEEL_FREERTOS_PORT_POSIX
static uint32_t g_max_cycles = 0u;
#endif

static bool app_log_lock(void *ctx)
{
    osal_mutex_t *mtx = (osal_mutex_t *)ctx;
    return (osal_mutex_lock(mtx, APP_MUTEX_TIMEOUT_MS) == KEEL_OK);
}

static void app_log_unlock(void *ctx)
{
    osal_mutex_t *mtx = (osal_mutex_t *)ctx;
    osal_mutex_unlock(mtx);
}

static void app_worker_task_fn(void *arg)
{
    TickType_t last_wake = xTaskGetTickCount();

    UNUSED(arg);
    for (;;)
    {
        uint32_t ticks = 0u;

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_WORKER_PERIOD_MS));
        if (kv_add_u32(&g_kv, APP_KV_KEY_WORKER_TICKS, 1u, &ticks) == KEEL_OK)
        {
            LOG_D(APP_TAG, "[worker] tick=%lu", (unsigned long)ticks);
        }
    }
}

static void app_heartbeat_task_fn(void *arg)
{
    uint32_t seq = 0u;
    TickType_t last_wake = xTaskGetTickCount();

    UNUSED(arg);
    for (;;)
    {
        app_hb_event_t ev = {0u, 0u, 0u};
        uint32_t period_ms = APP_HEARTBEAT_PERIOD_MS;
        keel_err_t err = KEEL_OK;

        seq++;
        bsp_watchdog_kick();
        if (g_hb_led != NULL)
        {
            err = drv_led_toggle(g_hb_led);
            if (err != KEEL_OK)
            {
                LOG_W(APP_TAG, "[hb] LED toggle failed: %s", keel_err_str(err));
            }
        }

        ev.seq = seq;
        ev.uptime_ms = osal_get_tick_ms();
        if (kv_get_u32(&g_kv, APP_KV_KEY_WORKER_TICKS, &ev.worker_ticks) != KEEL_OK)
        {
            ev.worker_ticks = 0u;
        }

        if (xQueueSend(g_event_q, &ev, pdMS_TO_TICKS(APP_MUTEX_TIMEOUT_MS)) != pdTRUE)
        {
            LOG_W(APP_TAG, "[hb] queue send timeout");
        }

        if (kv_get_u32(&g_kv, APP_KV_KEY_HB_PERIOD, &period_ms) != KEEL_OK)
        {
            period_ms = APP_HEARTBEAT_PERIOD_MS;
        }
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(period_ms));
    }
}

static void app_telemetry_task_fn(void *arg)
{
    app_hb_event_t ev = {0u, 0u, 0u};

    UNUSED(arg);
    for (;;)
    {
        if (xQueueReceive(g_event_q, &ev, portMAX_DELAY) == pdTRUE)
        {
            LOG_I(APP_TAG, "[telemetry] hb #%lu (uptime=%lu ms, worker_ticks=%lu)",
                  (unsigned long)ev.seq, (unsigned long)ev.uptime_ms,
                  (unsigned long)ev.worker_ticks);

#ifdef KEEL_FREERTOS_PORT_POSIX
            if ((g_max_cycles > 0u) && (ev.seq >= g_max_cycles))
            {
                LOG_I(APP_TAG, "RTOS completed %lu cycles, stopping scheduler",
                      (unsigned long)ev.seq);
                vTaskEndScheduler();
                vTaskDelete(NULL);
            }
#endif
        }
    }
}

int keel_target_run(uint32_t max_cycles)
{
    keel_err_t err = KEEL_OK;

    err = app_boot_stages_1_to_3();
    if (err != KEEL_OK)
    {
        return (int)err;
    }

    err = kv_store_init(&g_kv, g_kv_slots, APP_KV_CAPACITY);
    if (err != KEEL_OK)
    {
        return (int)err;
    }
    err = kv_set_u32(&g_kv, APP_KV_KEY_HB_PERIOD, APP_HEARTBEAT_PERIOD_MS);
    if (err != KEEL_OK)
    {
        return (int)err;
    }
    err = kv_set_u32(&g_kv, APP_KV_KEY_WORKER_TICKS, 0u);
    if (err != KEEL_OK)
    {
        return (int)err;
    }

    err = osal_mutex_init(&g_log_mtx);
    if (err != KEEL_OK)
    {
        return (int)err;
    }
    log_set_lock(app_log_lock, app_log_unlock, &g_log_mtx);

    g_event_q = xQueueCreateStatic(APP_EVENT_QUEUE_LEN, sizeof(app_hb_event_t), g_event_q_storage,
                                   &g_event_q_buf);
    if (g_event_q == NULL)
    {
        return (int)KEEL_ERR_FAIL;
    }

    g_hb_led = bsp_heartbeat_led();
#ifdef KEEL_FREERTOS_PORT_POSIX
    g_max_cycles = max_cycles;
#else
    UNUSED(max_cycles);
#endif

    if ((xTaskCreateStatic(app_worker_task_fn, "worker", APP_TASK_STACK_WORDS, NULL, 1u,
                           g_worker_stack, &g_worker_tcb) == NULL) ||
        (xTaskCreateStatic(app_heartbeat_task_fn, "hb", APP_TASK_STACK_WORDS, NULL, 2u, g_hb_stack,
                           &g_hb_tcb) == NULL) ||
        (xTaskCreateStatic(app_telemetry_task_fn, "telem", APP_TASK_STACK_WORDS, NULL, 3u,
                           g_telemetry_stack, &g_telemetry_tcb) == NULL))
    {
        return (int)KEEL_ERR_FAIL;
    }

    LOG_I(APP_TAG, "[Stage 4] Starting native FreeRTOS scheduler (3 tasks)");
    vTaskStartScheduler();
    return 0;
}
