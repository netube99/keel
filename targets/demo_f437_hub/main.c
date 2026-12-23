#include "board.h"
#include "bsp/bsp_demo_io.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/types.h"
#include "drivers/demo_nor_flash.h"
#include "middleware/demo_telemetry.h"
#include "middleware/rtos/demo_hub_svc.h"
#include "targets/demo_f437_hub/dsp_task.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <stdbool.h>
#include <stdint.h>

#define HUB_TAG "f437_hub"
#define HUB_WDT_TIMEOUT_MS 2000u
#define HUB_LOG_LOCK_TIMEOUT_MS 100u
#define HUB_MON_PERIOD_MS 1000u
#define HUB_MON_STACK_WORDS 256u
#define HUB_NOR_TIMEOUT_MS 50u

static StaticSemaphore_t g_log_mutex_buf;
static SemaphoreHandle_t g_log_mutex = NULL;
static StaticTask_t g_mon_tcb;
static StackType_t g_mon_stack[HUB_MON_STACK_WORDS];
static demo_telemetry_t g_telem;
static demo_hub_svc_t g_hub_svc;
static demo_nor_flash_t g_nor_dev;

static bool hub_log_lock(void *ctx)
{
    return xSemaphoreTake((SemaphoreHandle_t)ctx, pdMS_TO_TICKS(HUB_LOG_LOCK_TIMEOUT_MS)) == pdTRUE;
}

static void hub_log_unlock(void *ctx)
{
    (void)xSemaphoreGive((SemaphoreHandle_t)ctx);
}

static void on_button_isr(void *ctx)
{
    BaseType_t woken = pdFALSE;
    demo_hub_event_t ev = {.type = DEMO_HUB_EVT_BUTTON};

    KEEL_UNUSED(ctx);
    if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
    {
        return;
    }
    demo_hub_svc_post_from_isr(&g_hub_svc, &ev, &woken);
    portYIELD_FROM_ISR(woken);
}

static void on_hub_event(const demo_hub_event_t *ev, const demo_telemetry_snapshot_t *snap,
                         void *ctx)
{
    KEEL_UNUSED(ctx);
    if (ev->type == DEMO_HUB_EVT_BUTTON)
    {
        bsp_demo_led_toggle(BSP_DEMO_LED_ALERT);
        KEEL_LOG_I(HUB_TAG, "button press #%lu (samples=%lu)",
                   (unsigned long)g_hub_svc.button_presses, (unsigned long)snap->sample_count);
    }
    else
    {
        KEEL_LOG_D(HUB_TAG, "sample #%lu temp=%d.%dC vdd=%umV noise=%d.%ddB",
                   (unsigned long)snap->sample_count, (int)(snap->last_temp_deci_c / 10),
                   (int)((snap->last_temp_deci_c < 0) ? -(snap->last_temp_deci_c % 10)
                                                      : (snap->last_temp_deci_c % 10)),
                   (unsigned int)snap->last_vdd_mv, (int)(snap->extra_metric / 10),
                   (int)((snap->extra_metric < 0) ? -(snap->extra_metric % 10)
                                                  : (snap->extra_metric % 10)));
    }
}

static void hub_probe_nor_once(void)
{
    demo_nor_probe_info_t info;
    keel_err_t err = demo_nor_flash_probe(&g_nor_dev, HUB_NOR_TIMEOUT_MS, &info);

    if (err == KEEL_OK)
    {
        KEEL_LOG_I(HUB_TAG, "NOR JEDEC=%02x:%02x:%02x size=%luKB sfdp=%u head_crc=0x%08lx",
                   (unsigned int)info.mfr_id, (unsigned int)info.mem_type,
                   (unsigned int)info.cap_code, (unsigned long)(info.size_bytes / 1024u),
                   info.sfdp_valid ? 1u : 0u, (unsigned long)info.head_crc32);
    }
    else
    {
        KEEL_LOG_W(HUB_TAG, "NOR probe failed: %s", keel_err_str(err));
    }
}

static void hub_monitor_task(void *arg)
{
    KEEL_UNUSED(arg);

    /* Defer blocking driver probe (uses keel_delay_ms) until scheduler is running. */
    keel_delay_ms(10u);
    hub_probe_nor_once();

    for (;;)
    {
        demo_telemetry_snapshot_t snap;
        board_rt_irq_stats_t rt_stats;
        uint8_t frame[DEMO_TELEM_FRAME_SIZE];

        keel_bsp_watchdog_kick();
        bsp_demo_led_toggle(BSP_DEMO_LED_HEARTBEAT);
        board_rt_irq_get_stats(&rt_stats);

        if (demo_telemetry_snapshot(&g_telem, &snap, frame, sizeof(frame)) == KEEL_OK)
        {
            uint32_t crc = (uint32_t)frame[12] | ((uint32_t)frame[13] << 8u) |
                           ((uint32_t)frame[14] << 16u) | ((uint32_t)frame[15] << 24u);
            KEEL_LOG_I(HUB_TAG,
                       "n=%lu T=%d.%dC Vdd=%umV noise=%d.%ddB rt_isr=%lu jit=%lucyc hwm=%u "
                       "crc=0x%08lx",
                       (unsigned long)snap.sample_count, (int)(snap.last_temp_deci_c / 10),
                       (int)((snap.last_temp_deci_c < 0) ? -(snap.last_temp_deci_c % 10)
                                                         : (snap.last_temp_deci_c % 10)),
                       (unsigned int)snap.last_vdd_mv, (int)(snap.extra_metric / 10),
                       (int)((snap.extra_metric < 0) ? -(snap.extra_metric % 10)
                                                     : (snap.extra_metric % 10)),
                       (unsigned long)rt_stats.isr_count, (unsigned long)rt_stats.max_jitter_cycles,
                       (unsigned int)uxTaskGetStackHighWaterMark(NULL), (unsigned long)crc);
        }
        keel_delay_ms(HUB_MON_PERIOD_MS);
    }
}

static void report_boot(void)
{
    const keel_fw_info_t *info = keel_fw_info_get();
    keel_bsp_fault_info_t fault;

    KEEL_LOG_I(HUB_TAG, "target=%s board=%s v%u.%u.%u git=%s%s", info->target, info->board,
               (unsigned int)info->ver_major, (unsigned int)info->ver_minor,
               (unsigned int)info->ver_patch, info->git_hash,
               (info->git_dirty != 0u) ? "-dirty" : "");
    KEEL_LOG_I(HUB_TAG, "reset=%s clock=%s", keel_bsp_reset_reason(), keel_bsp_clock_desc());
    if (keel_bsp_last_fault(&fault))
    {
        bsp_demo_led_set(BSP_DEMO_LED_ALERT, true);
        KEEL_LOG_W(HUB_TAG, "prev fault: type=%u line=%lu pc=0x%08lx ra=0x%08lx err=%s",
                   (unsigned int)fault.type, (unsigned long)fault.line, (unsigned long)fault.pc,
                   (unsigned long)fault.ra, keel_err_str(fault.err));
        KEEL_LOG_W(HUB_TAG, "prev fault aux: CFSR=0x%08lx HFSR=0x%08lx MMFAR=0x%08lx BFAR=0x%08lx",
                   (unsigned long)fault.aux[0], (unsigned long)fault.aux[1],
                   (unsigned long)fault.aux[2], (unsigned long)fault.aux[3]);
    }
}

int main(void)
{
    const demo_nor_ops_t *nor_ops = NULL;
    void *nor_ctx = NULL;
    keel_err_t err = keel_bsp_clock_init();

    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_watchdog_init(HUB_WDT_TIMEOUT_MS);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_diag_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = bsp_demo_io_init(on_button_isr, NULL);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    report_boot();

    err = board_qspi_nor_init(&nor_ops, &nor_ctx);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = demo_nor_flash_init(&g_nor_dev, nor_ops, nor_ctx);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }

    demo_telemetry_init(&g_telem, DEMO_TELEM_FLAG_RTOS_HUB);
    err = demo_hub_svc_start(&g_hub_svc, &g_telem, tskIDLE_PRIORITY + 2u, on_hub_event, NULL);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = hub_dsp_start(&g_hub_svc);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = board_rt_irq_start();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }

    g_log_mutex = xSemaphoreCreateMutexStatic(&g_log_mutex_buf);
    if ((g_log_mutex == NULL) ||
        (xTaskCreateStatic(hub_monitor_task, "mon", HUB_MON_STACK_WORDS, NULL,
                           tskIDLE_PRIORITY + 1u, g_mon_stack, &g_mon_tcb) == NULL))
    {
        keel_bsp_fatal(KEEL_ERR_NO_MEM);
    }

    KEEL_LOG_I(HUB_TAG, "starting native FreeRTOS hub (3 static tasks + Pri-2 hard-RT ISR)");
    /* Register mutex lock only after the last pre-scheduler log call. */
    keel_log_set_lock(hub_log_lock, hub_log_unlock, g_log_mutex);
    vTaskStartScheduler();
    keel_bsp_fatal(KEEL_ERR_FAIL);
}
