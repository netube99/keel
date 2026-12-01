#include "app/app.h"
#include "bsp/bsp.h"

#include "core/assert.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/types.h"
#include "drivers/led.h"
#include "hal/osal.h"
#include "middleware/kv.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include <stddef.h>

#define APP_TAG "app"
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

static const drv_led_cfg_t *g_hb_led = NULL;
static uint32_t g_max_cycles = 0u;

static void app_assert_handler(const char *file, uint32_t line,
                               const char *expr)
{
    LOG_E(APP_TAG, "ASSERT FAILED: %s (%s:%lu)", expr, file,
          (unsigned long)line);
    bsp_fatal(KEEL_ERR_FAIL);
}

static void app_print_fw_info(void)
{
    const fw_info_t *info = fw_info_get();

    LOG_I(APP_TAG, "=== Firmware Metadata ===");
    LOG_I(APP_TAG, "Board : %s (rev %s)", info->board, info->board_rev);
    LOG_I(APP_TAG, "Git   : %s%s", info->git_hash,
          info->git_dirty ? "-dirty" : "");
    LOG_I(APP_TAG, "Build : %s @ %s", info->build_type, info->build_time);
}

static const char *app_fault_type_str(bsp_fault_type_t type)
{
    switch (type)
    {
    case BSP_FAULT_HARDFAULT:
        return "HardFault";
    case BSP_FAULT_NMI:
        return "NMI";
    case BSP_FAULT_FATAL:
        return "bsp_fatal";
    case BSP_FAULT_NONE:
    default:
        return "none";
    }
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
            if (osal_mutex_lock(&g_log_mtx, APP_MUTEX_TIMEOUT_MS) == KEEL_OK)
            {
                LOG_D(APP_TAG, "[worker] tick=%lu", (unsigned long)ticks);
                osal_mutex_unlock(&g_log_mtx);
            }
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
        if (kv_get_u32(&g_kv, APP_KV_KEY_WORKER_TICKS, &ev.worker_ticks) !=
            KEEL_OK)
        {
            ev.worker_ticks = 0u;
        }

        if (xQueueSend(g_event_q, &ev, pdMS_TO_TICKS(APP_MUTEX_TIMEOUT_MS)) !=
            pdTRUE)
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
            if (osal_mutex_lock(&g_log_mtx, APP_MUTEX_TIMEOUT_MS) == KEEL_OK)
            {
                LOG_I(APP_TAG,
                      "[telemetry] hb #%lu (uptime=%lu ms, worker_ticks=%lu)",
                      (unsigned long)ev.seq, (unsigned long)ev.uptime_ms,
                      (unsigned long)ev.worker_ticks);
                osal_mutex_unlock(&g_log_mtx);
            }

            if ((g_max_cycles > 0u) && (ev.seq >= g_max_cycles))
            {
                LOG_I(APP_TAG, "RTOS completed %lu cycles, stopping scheduler",
                      (unsigned long)ev.seq);
#ifdef KEEL_FREERTOS_PORT_POSIX
                vTaskEndScheduler();
#endif
                return;
            }
        }
    }
}

int app_run(uint32_t max_cycles)
{
    keel_err_t err = KEEL_OK;
    bsp_fault_info_t fault = {
        .type = BSP_FAULT_NONE,
        .pc = 0u,
        .lr = 0u,
        .psr = 0u,
        .err = KEEL_OK,
    };

    core_assert_set_handler(app_assert_handler);

    /* Stage 1: Clock tree, core timebase, early hardware prep */
    err = bsp_stage1_early_init();
    if (err != KEEL_OK)
    {
        return (int)err;
    }

    /* Stage 2: Diagnostic UART and logging sink */
    err = bsp_stage2_diag_init();
    if (err != KEEL_OK)
    {
        return (int)err;
    }

    LOG_I(APP_TAG, "[Stage 1] Early clock & timebase ready");
    LOG_I(APP_TAG, "[Stage 2] Diagnostic channel ready");
    LOG_I(APP_TAG, "Reset : %s", bsp_reset_reason());
    LOG_I(APP_TAG, "Clock : %s", bsp_clock_desc());
    if (bsp_last_fault(&fault))
    {
        LOG_W(APP_TAG,
              "Previous fault: %s (pc=0x%08lX lr=0x%08lX psr=0x%08lX err=%s)",
              app_fault_type_str(fault.type), (unsigned long)fault.pc,
              (unsigned long)fault.lr, (unsigned long)fault.psr,
              keel_err_str(fault.err));
    }
    app_print_fw_info();

    /* Stage 3: Board/external devices & self-check */
    err = bsp_stage3_device_init();
    if (err != KEEL_OK)
    {
        LOG_E(APP_TAG, "[Stage 3] Board device init failed: %s",
              keel_err_str(err));
        return (int)err;
    }
    LOG_I(APP_TAG, "[Stage 3] Board devices ready");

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

    g_event_q = xQueueCreateStatic(APP_EVENT_QUEUE_LEN, sizeof(app_hb_event_t),
                                   g_event_q_storage, &g_event_q_buf);
    if (g_event_q == NULL)
    {
        return (int)KEEL_ERR_FAIL;
    }

    g_hb_led = bsp_heartbeat_led();
    g_max_cycles = max_cycles;

    if ((xTaskCreateStatic(app_worker_task_fn, "worker", APP_TASK_STACK_WORDS,
                           NULL, 1u, g_worker_stack, &g_worker_tcb) == NULL) ||
        (xTaskCreateStatic(app_heartbeat_task_fn, "hb", APP_TASK_STACK_WORDS,
                           NULL, 2u, g_hb_stack, &g_hb_tcb) == NULL) ||
        (xTaskCreateStatic(app_telemetry_task_fn, "telem", APP_TASK_STACK_WORDS,
                           NULL, 3u, g_telemetry_stack,
                           &g_telemetry_tcb) == NULL))
    {
        return (int)KEEL_ERR_FAIL;
    }

    LOG_I(APP_TAG, "[Stage 4] Starting native FreeRTOS scheduler (3 tasks)");
    vTaskStartScheduler();
    return 0;
}
