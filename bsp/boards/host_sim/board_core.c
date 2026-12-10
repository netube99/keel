#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"
#include "host_port.h"

#include "core/reset.h"
#include "core/types.h"

#include <stdio.h>
#include <stdlib.h>

static bool g_reset_latched = false;
static uint32_t g_latched_epoch = 0u;
static uint32_t g_reset_cause = KEEL_RESET_NONE;
static uint32_t g_reset_raw = 0u;

static void host_latch_reset_impl(bool allow_handoff_inherit)
{
    uint32_t epoch = host_sim_reset_epoch();

    if (g_reset_latched && (g_latched_epoch == epoch))
    {
        return;
    }
    g_reset_latched = true;
    g_latched_epoch = epoch;

    if (allow_handoff_inherit && keel_boot_inherit_reset(&g_reset_cause, &g_reset_raw))
    {
        return;
    }

    g_reset_cause = host_sim_latch_hw_reset(&g_reset_raw);
}

keel_err_t keel_bsp_clock_init(void)
{
    return host_time_init();
}

uint32_t keel_bsp_cpu_clock_hz(void)
{
    return 1000000u;
}

const char *keel_bsp_clock_desc(void)
{
    return "host monotonic clock";
}

uint32_t keel_boot_hw_reset_cause(uint32_t *out_raw)
{
    host_latch_reset_impl(false);
    if (out_raw != NULL)
    {
        *out_raw = g_reset_raw;
    }
    return g_reset_cause;
}

const char *keel_bsp_reset_reason(void)
{
    host_latch_reset_impl(true);
    return keel_reset_cause_str(g_reset_cause, "host process");
}

bool keel_bsp_peek_fault(keel_bsp_fault_info_t *out_info)
{
    return host_sim_fault_read(out_info, false);
}

bool keel_bsp_last_fault(keel_bsp_fault_info_t *out_info)
{
    return host_sim_fault_read(out_info, true);
}

keel_err_t keel_bsp_watchdog_init(uint32_t timeout_ms)
{
    KEEL_UNUSED(timeout_ms);
    return KEEL_OK;
}

void keel_bsp_watchdog_kick(void)
{
}

void keel_bsp_emergency_write(const char *data, size_t len)
{
    if ((data != NULL) && (len > 0u))
    {
        (void)fwrite(data, 1u, len, stderr);
        (void)fflush(stderr);
    }
}

KEEL_WEAK void keel_bsp_fault_emergency_hook(void)
{
}

KEEL_NORETURN void keel_bsp_fatal(keel_err_t err)
{
    host_boot_trap_event_t ev = {
        .kind = HOST_BOOT_TRAP_FATAL,
        .target_slot_id = 0u,
        .cmd = KEEL_BOOT_CMD_NONE,
        .cmd_arg = 0u,
        .err = err,
    };

    host_sim_dispatch_trap(&ev);
    exit(1);
}
