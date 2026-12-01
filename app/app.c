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

#define APP_TAG "app"
#define APP_HEARTBEAT_PERIOD_MS 500u
#define APP_WORKER_PERIOD_MS 200u
#define APP_EVENT_QUEUE_CAP 4u
#define APP_KV_CAPACITY 4u
#define APP_MUTEX_TIMEOUT_MS 100u

#define APP_KV_KEY_HB_PERIOD "hb_period"
#define APP_KV_KEY_WORKER_TICKS "worker_ticks"

#define APP_HB_STACK_WORDS 224u
#define APP_TELEMETRY_STACK_WORDS 224u
#define APP_WORKER_STACK_WORDS 192u

#define APP_HB_TASK_PRIO 2u
#define APP_TELEMETRY_TASK_PRIO 1u
#define APP_WORKER_TASK_PRIO 1u

typedef struct
{
    uint32_t seq;
    uint32_t uptime_ms;
    uint32_t worker_ticks;
} app_hb_event_t;

static const drv_led_cfg_t *g_hb_led = NULL;
static uint32_t g_max_cycles = 0u;

static kv_store_t g_kv;
static kv_slot_t g_kv_slots[APP_KV_CAPACITY];

static osal_mutex_t g_log_mtx;
static osal_queue_t g_event_q;
static app_hb_event_t g_event_q_buf[APP_EVENT_QUEUE_CAP];

static osal_task_t g_hb_task;
static osal_stack_t g_hb_stack[APP_HB_STACK_WORDS];

static osal_task_t g_telemetry_task;
static osal_stack_t g_telemetry_stack[APP_TELEMETRY_STACK_WORDS];

static osal_task_t g_worker_task;
static osal_stack_t g_worker_stack[APP_WORKER_STACK_WORDS];

static void app_assert_handler(const char *file, uint32_t line,
                               const char *expr)
{
    LOG_E(APP_TAG, "ASSERT FAILED: %s (%s:%lu)", expr, file,
          (unsigned long)line);
    bsp_fatal(ERR_FAIL);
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

static void app_log_last_fault(const bsp_fault_info_t *fault)
{
    if (fault->type == BSP_FAULT_HARDFAULT)
    {
        LOG_E(APP_TAG, "Last HardFault: PC=0x%08lx LR=0x%08lx xPSR=0x%08lx",
              (unsigned long)fault->pc, (unsigned long)fault->lr,
              (unsigned long)fault->psr);
    }
    else if (fault->type == BSP_FAULT_NMI)
    {
        LOG_E(APP_TAG, "Last NMI Fault: err=%s", err_str(fault->err));
    }
    else if (fault->type == BSP_FAULT_FATAL)
    {
        LOG_E(APP_TAG, "Last Fatal: err=%s LR=0x%08lx", err_str(fault->err),
              (unsigned long)fault->lr);
    }
    else
    {
        LOG_W(APP_TAG, "Last Fault: unknown type=%u",
              (unsigned int)fault->type);
    }
}

static err_t app_init_kv(void)
{
    err_t err = kv_store_init(&g_kv, g_kv_slots, APP_KV_CAPACITY);
    if (err != ERR_OK)
    {
        return err;
    }

    err = kv_set_u32(&g_kv, APP_KV_KEY_HB_PERIOD, APP_HEARTBEAT_PERIOD_MS);
    if (err != ERR_OK)
    {
        return err;
    }

    return kv_set_u32(&g_kv, APP_KV_KEY_WORKER_TICKS, 0u);
}

static void app_worker_task_fn(void *arg)
{
    uint32_t last_wake_ms = osal_get_tick_ms();

    UNUSED(arg);

    for (;;)
    {
        uint32_t ticks = 0u;

        osal_delay_until(&last_wake_ms, APP_WORKER_PERIOD_MS);
        if (kv_add_u32(&g_kv, APP_KV_KEY_WORKER_TICKS, 1u, &ticks) == ERR_OK)
        {
            if (osal_mutex_lock(&g_log_mtx, APP_MUTEX_TIMEOUT_MS) == ERR_OK)
            {
                LOG_D(APP_TAG, "[worker] tick=%lu", (unsigned long)ticks);
                if (osal_mutex_unlock(&g_log_mtx) != ERR_OK)
                {
                    bsp_fatal(ERR_FAIL);
                }
            }
        }
    }
}

static void app_heartbeat_task_fn(void *arg)
{
    uint32_t seq = 0u;
    uint32_t last_wake_ms = osal_get_tick_ms();

    UNUSED(arg);

    for (;;)
    {
        app_hb_event_t ev = {0u, 0u, 0u};
        uint32_t period_ms = APP_HEARTBEAT_PERIOD_MS;
        err_t err = ERR_OK;

        seq++;
        bsp_watchdog_kick();
        if (g_hb_led != NULL)
        {
            err = drv_led_toggle(g_hb_led);
            if (err != ERR_OK)
            {
                LOG_W(APP_TAG, "[hb] LED toggle failed: %s", err_str(err));
            }
        }

        ev.seq = seq;
        ev.uptime_ms = osal_get_tick_ms();
        if (kv_get_u32(&g_kv, APP_KV_KEY_WORKER_TICKS, &ev.worker_ticks) !=
            ERR_OK)
        {
            ev.worker_ticks = 0u;
        }

        err = osal_queue_send(&g_event_q, &ev, APP_MUTEX_TIMEOUT_MS);
        if (err != ERR_OK)
        {
            LOG_W(APP_TAG, "[hb] queue send failed: %s", err_str(err));
        }

        if (kv_get_u32(&g_kv, APP_KV_KEY_HB_PERIOD, &period_ms) != ERR_OK)
        {
            period_ms = APP_HEARTBEAT_PERIOD_MS;
        }
        osal_delay_until(&last_wake_ms, period_ms);
    }
}

static void app_telemetry_task_fn(void *arg)
{
    app_hb_event_t ev = {0u, 0u, 0u};

    UNUSED(arg);

    for (;;)
    {
        if (osal_queue_recv(&g_event_q, &ev, OSAL_WAIT_FOREVER) == ERR_OK)
        {
            if (osal_mutex_lock(&g_log_mtx, APP_MUTEX_TIMEOUT_MS) == ERR_OK)
            {
                LOG_I(APP_TAG,
                      "[telemetry] hb #%lu (uptime=%lu ms, worker_ticks=%lu)",
                      (unsigned long)ev.seq, (unsigned long)ev.uptime_ms,
                      (unsigned long)ev.worker_ticks);
                if (osal_mutex_unlock(&g_log_mtx) != ERR_OK)
                {
                    bsp_fatal(ERR_FAIL);
                }
            }

            if ((g_max_cycles > 0u) && (ev.seq >= g_max_cycles))
            {
                LOG_I(APP_TAG, "RTOS completed %lu cycles, stopping scheduler",
                      (unsigned long)ev.seq);
                osal_stop_scheduler();
                return;
            }
        }
    }
}

static int app_run_rtos(void)
{
    err_t err = ERR_OK;
    const osal_task_cfg_t hb_cfg = {
        .name = "heartbeat",
        .entry = app_heartbeat_task_fn,
        .arg = NULL,
        .stack_buf = g_hb_stack,
        .stack_words = APP_HB_STACK_WORDS,
        .priority = APP_HB_TASK_PRIO,
    };
    const osal_task_cfg_t telemetry_cfg = {
        .name = "telemetry",
        .entry = app_telemetry_task_fn,
        .arg = NULL,
        .stack_buf = g_telemetry_stack,
        .stack_words = APP_TELEMETRY_STACK_WORDS,
        .priority = APP_TELEMETRY_TASK_PRIO,
    };
    const osal_task_cfg_t worker_cfg = {
        .name = "worker",
        .entry = app_worker_task_fn,
        .arg = NULL,
        .stack_buf = g_worker_stack,
        .stack_words = APP_WORKER_STACK_WORDS,
        .priority = APP_WORKER_TASK_PRIO,
    };

    err = osal_mutex_init(&g_log_mtx);
    if (err != ERR_OK)
    {
        return (int)err;
    }

    err = osal_queue_init(&g_event_q, g_event_q_buf, sizeof(app_hb_event_t),
                          APP_EVENT_QUEUE_CAP);
    if (err != ERR_OK)
    {
        return (int)err;
    }

    err = osal_task_create(&g_hb_task, &hb_cfg);
    if (err != ERR_OK)
    {
        return (int)err;
    }

    err = osal_task_create(&g_telemetry_task, &telemetry_cfg);
    if (err != ERR_OK)
    {
        return (int)err;
    }

    err = osal_task_create(&g_worker_task, &worker_cfg);
    if (err != ERR_OK)
    {
        return (int)err;
    }

    LOG_I(APP_TAG,
          "[Stage 4] Starting RTOS scheduler (tasks: heartbeat, telemetry, "
          "worker)");
    err = osal_start_scheduler();
    return (int)err;
}

static int app_run_baremetal(uint32_t max_cycles)
{
    err_t err = ERR_OK;
    uint32_t cycle = 0u;
    uint32_t period_ms = APP_HEARTBEAT_PERIOD_MS;
    uint32_t last_wake_ms = osal_get_tick_ms();

    if (kv_get_u32(&g_kv, APP_KV_KEY_HB_PERIOD, &period_ms) != ERR_OK)
    {
        period_ms = APP_HEARTBEAT_PERIOD_MS;
    }

    LOG_I(APP_TAG, "[Stage 4] Entering baremetal periodic loop (period=%lu ms)",
          (unsigned long)period_ms);

    while ((max_cycles == 0u) || (cycle < max_cycles))
    {
        cycle++;
        bsp_watchdog_kick();
        if (g_hb_led != NULL)
        {
            err = drv_led_toggle(g_hb_led);
            if (err != ERR_OK)
            {
                LOG_W(APP_TAG, "Heartbeat LED toggle failed: %s", err_str(err));
            }
        }
        LOG_I(APP_TAG, "heartbeat #%lu (uptime=%lu ms)", (unsigned long)cycle,
              (unsigned long)osal_get_tick_ms());
        osal_delay_until(&last_wake_ms, period_ms);
    }

    LOG_I(APP_TAG, "Completed %lu cycles, exiting cleanly",
          (unsigned long)cycle);
    return 0;
}

int app_run(uint32_t max_cycles)
{
    err_t err = ERR_OK;
    bsp_fault_info_t fault = {
        .type = BSP_FAULT_NONE,
        .pc = 0u,
        .lr = 0u,
        .psr = 0u,
        .err = ERR_OK,
    };

    g_max_cycles = max_cycles;
    core_assert_set_handler(app_assert_handler);

    /* Stage 1: Clock tree, core timebase, early hardware prep */
    err = bsp_stage1_early_init();
    if (err != ERR_OK)
    {
        return (int)err;
    }

    /* Stage 2: Diagnostic UART and logging sink */
    err = bsp_stage2_diag_init();
    if (err != ERR_OK)
    {
        return (int)err;
    }

    LOG_I(APP_TAG, "[Stage 1] Early clock & timebase ready");
    LOG_I(APP_TAG, "[Stage 2] Diagnostic channel ready");
    LOG_I(APP_TAG, "Reset : %s", bsp_reset_reason());
    LOG_I(APP_TAG, "Clock : %s", bsp_clock_desc());
    if (bsp_last_fault(&fault))
    {
        app_log_last_fault(&fault);
    }
    app_print_fw_info();

    /* Stage 3: Board/external devices & self-check */
    err = bsp_stage3_device_init();
    if (err != ERR_OK)
    {
        LOG_E(APP_TAG, "[Stage 3] Board device init failed: %s", err_str(err));
        return (int)err;
    }

    g_hb_led = bsp_heartbeat_led();
    LOG_I(APP_TAG, "[Stage 3] Board devices ready");

    /* Stage 4: Initialize middleware state and launch RTOS or baremetal loop */
    err = app_init_kv();
    if (err != ERR_OK)
    {
        LOG_E(APP_TAG, "[Stage 4] KV store init failed: %s", err_str(err));
        return (int)err;
    }

    if (osal_has_multitask())
    {
        return app_run_rtos();
    }

    return app_run_baremetal(max_cycles);
}
