#include "targets/demo_app/demo_app_common.h"
#include "bsp/demo_led.h"
#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"

#include "core/assert.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/osal.h"
#include "core/types.h"

#include <stdbool.h>
#include <stddef.h>

#define DEMO_APP_WDT_TIMEOUT_MS 2000u

static volatile bool g_in_assert = false;

static void demo_app_emergency_log_sink(const char *data, size_t len, const void *ctx)
{
    KEEL_UNUSED(ctx);
    keel_bsp_emergency_write(data, len);
}

static void demo_app_assert_handler(const char *file, uint32_t line, const char *expr)
{
    (void)keel_osal_irq_save();

    if (g_in_assert)
    {
        keel_bsp_fatal(KEEL_ERR_FAIL);
    }
    g_in_assert = true;

    /* Switch to lockless tick-ISR-free emergency sink to prevent deadlocks */
    keel_log_enter_panic_mode(demo_app_emergency_log_sink, NULL);
    KEEL_LOG_E(DEMO_APP_TAG, "ASSERT FAILED: %s (%s:%lu)", expr, file, (unsigned long)line);
    keel_bsp_fatal(KEEL_ERR_FAIL);
}

static void demo_app_print_fw_info(void)
{
    const keel_fw_info_t *info = keel_fw_info_get();

    KEEL_LOG_I(DEMO_APP_TAG, "=== Firmware Metadata ===");
    KEEL_LOG_I(DEMO_APP_TAG, "Target: %s (fw_id=%u, origin=0x%08lX)", info->target,
               (unsigned int)info->fw_id, (unsigned long)info->image_origin);
    KEEL_LOG_I(DEMO_APP_TAG, "Board : %s (rev %s) v%u.%u.%u", info->board, info->board_rev,
               (unsigned int)info->ver_major, (unsigned int)info->ver_minor,
               (unsigned int)info->ver_patch);
    KEEL_LOG_I(DEMO_APP_TAG, "Git   : %s%s", info->git_hash, info->git_dirty ? "-dirty" : "");
    KEEL_LOG_I(DEMO_APP_TAG, "Build : %s @ %s", info->build_type, info->build_time);
}

static const char *demo_app_fault_type_str(keel_bsp_fault_type_t type)
{
    switch (type)
    {
    case KEEL_BSP_FAULT_EXCEPTION:
        return "Exception";
    case KEEL_BSP_FAULT_NMI:
        return "NMI";
    case KEEL_BSP_FAULT_FATAL:
        return "keel_bsp_fatal";
    case KEEL_BSP_FAULT_NONE:
    default:
        return "none";
    }
}

keel_err_t demo_app_startup_stages_1_to_3(void)
{
    keel_err_t err = KEEL_OK;
    keel_bsp_fault_info_t fault = {
        .type = KEEL_BSP_FAULT_NONE,
        .owner_fw_id = 0u,
        .pc = 0u,
        .ra = 0u,
        .sp = 0u,
        .status = 0u,
        .aux = {0u, 0u, 0u, 0u},
        .aux_desc = NULL,
        .err = KEEL_OK,
    };

    keel_assert_set_handler(demo_app_assert_handler);

    /* Stage 1: Clock tree, monotonic timebase, and watchdog */
    err = keel_bsp_clock_init();
    if (err != KEEL_OK)
    {
        return err;
    }
    err = keel_bsp_watchdog_init(DEMO_APP_WDT_TIMEOUT_MS);
    if (err != KEEL_OK)
    {
        return err;
    }

    /* Stage 2: Diagnostic channel, reset reason, and previous fault dump */
    err = keel_bsp_diag_init();
    if (err != KEEL_OK)
    {
        return err;
    }

    KEEL_LOG_I(DEMO_APP_TAG, "[Stage 1] Early clock & timebase ready");
    KEEL_LOG_I(DEMO_APP_TAG, "[Stage 2] Diagnostic channel ready");
    KEEL_LOG_I(DEMO_APP_TAG, "Reset : %s", keel_bsp_reset_reason());
    KEEL_LOG_I(DEMO_APP_TAG, "Clock : %s", keel_bsp_clock_desc());
    if (keel_bsp_last_fault(&fault))
    {
        KEEL_LOG_W(DEMO_APP_TAG,
                   "Prev fault (fw_id=%u): %s pc=0x%08lX ra=0x%08lX sp=0x%08lX sr=0x%08lX err=%s",
                   (unsigned int)fault.owner_fw_id, demo_app_fault_type_str(fault.type),
                   (unsigned long)fault.pc, (unsigned long)fault.ra, (unsigned long)fault.sp,
                   (unsigned long)fault.status, keel_err_str(fault.err));
        if ((fault.aux[0] != 0u) || (fault.aux[1] != 0u) || (fault.aux[2] != 0u) ||
            (fault.aux[3] != 0u))
        {
            KEEL_LOG_W(DEMO_APP_TAG, "Fault aux (%s): 0x%08lX 0x%08lX 0x%08lX 0x%08lX",
                       (fault.aux_desc != NULL) ? fault.aux_desc : "raw",
                       (unsigned long)fault.aux[0], (unsigned long)fault.aux[1],
                       (unsigned long)fault.aux[2], (unsigned long)fault.aux[3]);
        }
    }
    demo_app_print_fw_info();

    /* Stage 3: Board/external devices & self-check (with active logging) */
    err = demo_bsp_led_init();
    if (err != KEEL_OK)
    {
        KEEL_LOG_E(DEMO_APP_TAG, "[Stage 3] Board device init failed: %s", keel_err_str(err));
        return err;
    }
    KEEL_LOG_I(DEMO_APP_TAG, "[Stage 3] Board devices ready");

    /* Confirm image health (no-op weak stub in standalone single-firmware builds) */
    keel_boot_confirm_image();

    return KEEL_OK;
}
