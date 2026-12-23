#include "board.h"
#include "bsp/bsp_demo_io.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/ringbuf.h"
#include "core/types.h"
#include "middleware/demo_telemetry.h"

#include <stdint.h>

#define NODE_TAG "l021_lp"
#define NODE_WDT_TIMEOUT_MS 4000u
#define NODE_SAMPLE_PERIOD_MS 1000u
#define NODE_ADC_TIMEOUT_MS 20u
#define NODE_BOOT_DEEPSLEEP_MS 500u
#define NODE_BTN_DEEPSLEEP_MS 1000u
#define NODE_EVT_RB_SIZE 16u
#define NODE_EVT_BUTTON 0x01u

static keel_ringbuf_t g_evt_rb;
static uint8_t g_evt_rb_storage[NODE_EVT_RB_SIZE];
static demo_telemetry_t g_telem;

static void on_button_isr(void *ctx)
{
    KEEL_UNUSED(ctx);
    /* SPSC lock-free ringbuf on Cortex-M0+: links cleanly without libatomic. */
    (void)keel_ringbuf_push(&g_evt_rb, NODE_EVT_BUTTON);
}

static void report_boot(void)
{
    const keel_fw_info_t *info = keel_fw_info_get();
    uint32_t reset_bits = keel_bsp_reset_cause_bits();
    keel_bsp_fault_info_t fault;

    KEEL_LOG_I(NODE_TAG, "%s@%s v%u.%u.%u git=%s%s", info->target, info->board,
               (unsigned int)info->ver_major, (unsigned int)info->ver_minor,
               (unsigned int)info->ver_patch, info->git_hash,
               (info->git_dirty != 0u) ? "-dirty" : "");
    KEEL_LOG_I(NODE_TAG, "reset=%s (0x%02lx) clk=%s", keel_bsp_reset_reason(),
               (unsigned long)reset_bits, keel_bsp_clock_desc());
    if ((reset_bits & KEEL_RESET_WDT) != 0u)
    {
        bsp_demo_led_set(BSP_DEMO_LED_ALERT, true);
    }
    if (keel_bsp_last_fault(&fault))
    {
        bsp_demo_led_set(BSP_DEMO_LED_ALERT, true);
        KEEL_LOG_W(NODE_TAG, "prev fault type=%u line=%lu pc=0x%08lx err=%s",
                   (unsigned int)fault.type, (unsigned long)fault.line, (unsigned long)fault.pc,
                   keel_err_str(fault.err));
    }
}

static void run_deepsleep_cycle(uint32_t duration_ms)
{
    uint32_t before_ms = keel_tick_ms();
    uint32_t slept_ms = 0u;
    keel_err_t err = KEEL_OK;

    KEEL_LOG_I(NODE_TAG, "deepsleep %lu ms (tick=%lu)", (unsigned long)duration_ms,
               (unsigned long)before_ms);
    keel_delay_ms(20u); /* Give RTT host a brief window to drain before clock gating. */
    keel_bsp_watchdog_kick();
    bsp_demo_led_set(BSP_DEMO_LED_STATUS, false);

    err = board_deepsleep_ms(duration_ms, &slept_ms);
    keel_bsp_watchdog_kick();
    bsp_demo_led_set(BSP_DEMO_LED_STATUS, true);

    if (err != KEEL_OK)
    {
        KEEL_LOG_E(NODE_TAG, "deepsleep err=%s", keel_err_str(err));
        return;
    }
    KEEL_LOG_I(NODE_TAG, "wakeup #%lu +%lu ms (tick=%lu)",
               (unsigned long)board_deepsleep_count_get(), (unsigned long)slept_ms,
               (unsigned long)keel_tick_ms());
}

static void sample_and_report(void)
{
    bsp_demo_adc_diag_t adc;
    demo_telemetry_snapshot_t snap;
    uint8_t frame[DEMO_TELEM_FRAME_SIZE];
    int16_t rail_span = 0;
    keel_err_t err = bsp_demo_adc_sample(&adc, NODE_ADC_TIMEOUT_MS);

    if (err != KEEL_OK)
    {
        KEEL_LOG_W(NODE_TAG, "adc err=%s", keel_err_str(err));
        return;
    }

    rail_span = (int16_t)((int32_t)adc.vdda_lsb - (int32_t)adc.vssa_lsb);
    err = demo_telemetry_record(&g_telem, rail_span, adc.vdd_mv,
                                (int16_t)board_deepsleep_count_get(), 0u);
    if (err != KEEL_OK)
    {
        KEEL_LOG_W(NODE_TAG, "telem err=%s", keel_err_str(err));
        return;
    }
    if (demo_telemetry_snapshot(&g_telem, &snap, frame, sizeof(frame)) == KEEL_OK)
    {
        uint32_t crc = (uint32_t)frame[12] | ((uint32_t)frame[13] << 8u) |
                       ((uint32_t)frame[14] << 16u) | ((uint32_t)frame[15] << 24u);

        KEEL_LOG_I(NODE_TAG, "#%lu Vdd=%umV ref=%u span=%d ds=%d crc=0x%08lx",
                   (unsigned long)snap.sample_count, (unsigned int)snap.last_vdd_mv,
                   (unsigned int)adc.vref_lsb, (int)snap.last_temp_deci_c, (int)snap.extra_metric,
                   (unsigned long)crc);
    }
}

int main(void)
{
    uint32_t next_sample_ms = 0u;
    keel_err_t err = keel_bsp_clock_init();

    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_watchdog_init(NODE_WDT_TIMEOUT_MS);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_diag_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_ringbuf_init(&g_evt_rb, g_evt_rb_storage, sizeof(g_evt_rb_storage));
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = bsp_demo_io_init(on_button_isr, NULL);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = bsp_demo_adc_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = board_power_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }

    /* Baremetal Zone A telemetry: lock_fn stays NULL (single main loop). */
    demo_telemetry_init(&g_telem, DEMO_TELEM_FLAG_DEEPSLEEP);
    report_boot();

    /* One controlled startup DeepSleep self-check, then lossless Sleep event loop. */
    run_deepsleep_cycle(NODE_BOOT_DEEPSLEEP_MS);
    next_sample_ms = keel_tick_ms();

    for (;;)
    {
        uint8_t ev = 0u;

        if (keel_ringbuf_pop(&g_evt_rb, &ev) == KEEL_OK)
        {
            if (ev == NODE_EVT_BUTTON)
            {
                run_deepsleep_cycle(NODE_BTN_DEEPSLEEP_MS);
                next_sample_ms = keel_tick_ms();
            }
            continue;
        }

        if (keel_tick_elapsed(next_sample_ms, NODE_SAMPLE_PERIOD_MS))
        {
            next_sample_ms = keel_tick_ms();
            keel_bsp_watchdog_kick();
            bsp_demo_led_toggle(BSP_DEMO_LED_HEARTBEAT);
            sample_and_report();
            continue;
        }

        /* Race-free Sleep entry: IRQs stay masked until WFI executes. */
        {
            uint32_t irq = keel_irq_save();

            if ((keel_ringbuf_avail(&g_evt_rb) == 0u) &&
                !keel_tick_elapsed(next_sample_ms, NODE_SAMPLE_PERIOD_MS))
            {
                keel_wfi_from_irq_disabled(irq);
            }
            else
            {
                keel_irq_restore(irq);
            }
        }
    }
}
