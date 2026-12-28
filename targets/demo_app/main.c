#include "bsp/bsp_demo_sensor.h"
#include "bsp/keel_bsp.h"
#include "core/assert.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "drivers/demo_sensor.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#define APP_TAG "app"
#define APP_TASK_STACK_WORDS 256u
#define APP_SAMPLE_PERIOD_MS 100u
#define APP_WATCHDOG_TIMEOUT_MS 2000u

static StaticTask_t g_app_task_tcb;
static StackType_t g_app_task_stack[APP_TASK_STACK_WORDS];
static StaticSemaphore_t g_log_mutex_buf;
static SemaphoreHandle_t g_log_mutex;
static demo_sensor_t g_sensor;

static bool app_log_lock(void *ctx)
{
    if ((xPortIsInsideInterrupt() != pdFALSE) ||
        (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
    {
        return false;
    }
    return (xSemaphoreTake((SemaphoreHandle_t)ctx, portMAX_DELAY) == pdTRUE);
}

static void app_log_unlock(void *ctx)
{
    KEEL_ASSERT(xSemaphoreGive((SemaphoreHandle_t)ctx) == pdTRUE);
}

static void app_task(void *arg)
{
    uint32_t seq = 0u;

    (void)arg;
    for (;;)
    {
        int32_t centi_c = 0;
        keel_err_t err = demo_sensor_read_centi_c(&g_sensor, &centi_c);
        if (err == KEEL_OK)
        {
            uint32_t mag = (centi_c < 0) ? (0u - (uint32_t)centi_c) : (uint32_t)centi_c;
            KEEL_LOG_I(APP_TAG, "sample=%lu temp=%s%lu.%02luC", (unsigned long)seq,
                       (centi_c < 0) ? "-" : "", (unsigned long)(mag / 100u),
                       (unsigned long)(mag % 100u));
        }
        else
        {
            KEEL_LOG_W(APP_TAG, "sensor err=%s", keel_err_str(err));
        }
        seq++;
        keel_bsp_watchdog_kick();
        keel_delay_ms(APP_SAMPLE_PERIOD_MS);
    }
}

int main(void)
{
    const keel_fw_info_t *fw = keel_fw_info_get();
    keel_bsp_fault_info_t fault;

    keel_err_t init_err = keel_bsp_clock_init();
    if (init_err == KEEL_OK)
    {
        init_err = keel_bsp_diag_init();
    }
    if (init_err == KEEL_OK)
    {
        init_err = keel_bsp_watchdog_init(APP_WATCHDOG_TIMEOUT_MS);
    }
    if (init_err != KEEL_OK)
    {
        keel_bsp_fatal(init_err);
    }

    KEEL_LOG_I(APP_TAG, "boot %s/%s v%u.%u.%u (%s, reset=%s)", fw->target, fw->board,
               (unsigned)fw->ver_major, (unsigned)fw->ver_minor, (unsigned)fw->ver_patch,
               keel_bsp_clock_desc(), keel_bsp_reset_reason());

    if (keel_bsp_last_fault(&fault))
    {
        KEEL_LOG_W(APP_TAG, "prev fault type=%u pc=0x%08lX ra=0x%08lX line=%lu err=%s",
                   (unsigned)fault.type, (unsigned long)fault.pc, (unsigned long)fault.ra,
                   (unsigned long)fault.line, keel_err_str(fault.err));
    }

    init_err = demo_sensor_init(&g_sensor, bsp_demo_sensor_ops(), NULL, 2u);
    if (init_err != KEEL_OK)
    {
        keel_bsp_fatal(init_err);
    }

    g_log_mutex = xSemaphoreCreateMutexStatic(&g_log_mutex_buf);
    KEEL_ASSERT(g_log_mutex != NULL);
    /* Register blocking RTOS log lock after pre-scheduler logs and before starting tasks. */
    keel_log_set_lock(app_log_lock, app_log_unlock, g_log_mutex);

    KEEL_ASSERT(xTaskCreateStatic(app_task, "app", APP_TASK_STACK_WORDS, NULL,
                                  tskIDLE_PRIORITY + 1u, g_app_task_stack,
                                  &g_app_task_tcb) != NULL);

    vTaskStartScheduler();
    keel_bsp_fatal(KEEL_ERR_FAIL);
}
