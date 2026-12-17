#include "board.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/types.h"

#define BLINKY_TAG "demo_blinky"
#define BLINKY_WDT_TIMEOUT_MS 2000u
#define BLINKY_PERIOD_MS 500u

static void blinky_report_boot(void)
{
    const keel_fw_info_t *info = keel_fw_info_get();
    keel_bsp_fault_info_t fault;

    KEEL_LOG_I(BLINKY_TAG, "target=%s board=%s v%u.%u.%u git=%s%s type=%s", info->target,
               info->board, (unsigned int)info->ver_major, (unsigned int)info->ver_minor,
               (unsigned int)info->ver_patch, info->git_hash,
               (info->git_dirty != 0u) ? "-dirty" : "", info->build_type);
    KEEL_LOG_I(BLINKY_TAG, "reset=%s clock=%s", keel_bsp_reset_reason(), keel_bsp_clock_desc());
    if (keel_bsp_last_fault(&fault))
    {
        KEEL_LOG_W(BLINKY_TAG,
                   "prev fault: type=%u line=%lu pc=0x%08lx ra=0x%08lx sp=0x%08lx err=%s",
                   (unsigned int)fault.type, (unsigned long)fault.line, (unsigned long)fault.pc,
                   (unsigned long)fault.ra, (unsigned long)fault.sp, keel_err_str(fault.err));
    }
}

int main(void)
{
    keel_err_t err = keel_bsp_clock_init();

    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_watchdog_init(BLINKY_WDT_TIMEOUT_MS);
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    err = keel_bsp_diag_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    blinky_report_boot();

    err = board_led_init();
    if (err != KEEL_OK)
    {
        keel_bsp_fatal(err);
    }
    KEEL_LOG_I(BLINKY_TAG, "baremetal heartbeat started (period=%u ms)",
               (unsigned int)BLINKY_PERIOD_MS);

    for (;;)
    {
        keel_bsp_watchdog_kick();
        board_led_heartbeat_toggle();
        KEEL_LOG_D(BLINKY_TAG, "uptime=%lu ms", (unsigned long)keel_tick_ms());
        keel_delay_ms(BLINKY_PERIOD_MS);
    }
}
