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
#define APP_KV_CAPACITY 4u
#define APP_KV_KEY_HB_PERIOD "hb_ms"

static kv_store_t g_kv;
static kv_slot_t g_kv_slots[APP_KV_CAPACITY];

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

int app_run(uint32_t max_cycles)
{
    keel_err_t err = KEEL_OK;
    uint32_t cycle = 0u;
    uint32_t last_wake_ms = 0u;
    uint32_t period_ms = APP_HEARTBEAT_PERIOD_MS;
    const drv_led_cfg_t *hb_led = NULL;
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

    /* Stage 4: Baremetal periodic heartbeat loop */
    hb_led = bsp_heartbeat_led();
    LOG_I(APP_TAG, "[Stage 4] Entering baremetal periodic loop (period=%lu ms)",
          (unsigned long)APP_HEARTBEAT_PERIOD_MS);

    last_wake_ms = osal_get_tick_ms();
    while ((max_cycles == 0u) || (cycle < max_cycles))
    {
        cycle++;
        bsp_watchdog_kick();

        if (hb_led != NULL)
        {
            err = drv_led_toggle(hb_led);
            if (err != KEEL_OK)
            {
                LOG_W(APP_TAG, "Heartbeat LED toggle failed: %s",
                      keel_err_str(err));
            }
        }

        LOG_I(APP_TAG, "heartbeat #%lu (uptime=%lu ms)", (unsigned long)cycle,
              (unsigned long)osal_get_tick_ms());

        if (kv_get_u32(&g_kv, APP_KV_KEY_HB_PERIOD, &period_ms) != KEEL_OK)
        {
            period_ms = APP_HEARTBEAT_PERIOD_MS;
        }
        osal_delay_until(&last_wake_ms, period_ms);
    }

    LOG_I(APP_TAG, "Completed %lu cycles, exiting cleanly",
          (unsigned long)cycle);
    return 0;
}
