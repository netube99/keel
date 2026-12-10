#include "bsp/demo_led.h"
#include "bsp/keel_bsp.h"
#include "core/entry.h"
#include "core/err.h"
#include "core/log.h"
#include "core/osal.h"
#include "drivers/demo_led.h"
#include "middleware/demo_kv.h"
#include "targets/demo_app/demo_app_common.h"

#define DEMO_APP_HEARTBEAT_PERIOD_MS 500u
#define DEMO_APP_KV_CAPACITY 4u
#define DEMO_APP_KV_KEY_HB_PERIOD "hb_ms"

static demo_kv_store_t g_kv;
static demo_kv_slot_t g_kv_slots[DEMO_APP_KV_CAPACITY];

int keel_target_run(uint32_t max_cycles)
{
    keel_err_t err = KEEL_OK;
    uint32_t cycle = 0u;
    uint32_t last_wake_ms = 0u;
    uint32_t period_ms = DEMO_APP_HEARTBEAT_PERIOD_MS;
    demo_led_t *hb_led = NULL;

    err = demo_app_startup_stages_1_to_3();
    if (err != KEEL_OK)
    {
        return (int)err;
    }

    err = demo_kv_store_init(&g_kv, g_kv_slots, DEMO_APP_KV_CAPACITY);
    if (err != KEEL_OK)
    {
        return (int)err;
    }
    err = demo_kv_set_u32(&g_kv, DEMO_APP_KV_KEY_HB_PERIOD, DEMO_APP_HEARTBEAT_PERIOD_MS);
    if (err != KEEL_OK)
    {
        return (int)err;
    }

    /* Stage 4: Baremetal periodic heartbeat loop */
    hb_led = demo_bsp_heartbeat_led();
    KEEL_LOG_I(DEMO_APP_TAG, "[Stage 4] Entering baremetal periodic loop (period=%lu ms)",
               (unsigned long)DEMO_APP_HEARTBEAT_PERIOD_MS);

    last_wake_ms = keel_osal_get_tick_ms();
    while ((max_cycles == 0u) || (cycle < max_cycles))
    {
        cycle++;
        keel_bsp_watchdog_kick();

        if (hb_led != NULL)
        {
            err = demo_led_toggle(hb_led);
            if (err != KEEL_OK)
            {
                KEEL_LOG_W(DEMO_APP_TAG, "Heartbeat LED toggle failed: %s", keel_err_str(err));
            }
        }

        KEEL_LOG_I(DEMO_APP_TAG, "heartbeat #%lu (uptime=%lu ms)", (unsigned long)cycle,
                   (unsigned long)keel_osal_get_tick_ms());

        if (demo_kv_get_u32(&g_kv, DEMO_APP_KV_KEY_HB_PERIOD, &period_ms) != KEEL_OK)
        {
            period_ms = DEMO_APP_HEARTBEAT_PERIOD_MS;
        }
        keel_osal_delay_until(&last_wake_ms, period_ms);
    }

    KEEL_LOG_I(DEMO_APP_TAG, "Completed %lu cycles, exiting cleanly", (unsigned long)cycle);
    return 0;
}
