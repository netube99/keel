#include "bsp/demo_led.h"
#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/log.h"
#include "core/types.h"
#include "host_port.h"
#include "targets/demo_app/demo_app_common.h"
#include "tests/test_harness.h"

#include <stdbool.h>

typedef struct
{
    keel_err_t clock_rc;
    keel_err_t wdt_rc;
    keel_err_t diag_rc;
    keel_err_t led_rc;
    bool inject_fault;
    uint32_t diag_lines;
    uint32_t confirm_calls;
} fake_bsp_cfg_t;

static fake_bsp_cfg_t g_fake = {
    .clock_rc = KEEL_OK,
    .wdt_rc = KEEL_OK,
    .diag_rc = KEEL_OK,
    .led_rc = KEEL_OK,
    .inject_fault = false,
    .diag_lines = 0u,
    .confirm_calls = 0u,
};

static void fake_log_sink(const char *data, size_t len, const void *ctx)
{
    KEEL_UNUSED(data);
    KEEL_UNUSED(len);
    KEEL_UNUSED(ctx);
    g_fake.diag_lines++;
}

keel_err_t keel_bsp_clock_init(void)
{
    if (g_fake.clock_rc != KEEL_OK)
    {
        return g_fake.clock_rc;
    }
    return host_time_init();
}

keel_err_t keel_bsp_watchdog_init(uint32_t timeout_ms)
{
    KEEL_UNUSED(timeout_ms);
    return g_fake.wdt_rc;
}

keel_err_t keel_bsp_diag_init(void)
{
    if (g_fake.diag_rc != KEEL_OK)
    {
        return g_fake.diag_rc;
    }
    keel_log_init(fake_log_sink, NULL, NULL);
    keel_log_set_level(KEEL_LOG_LEVEL_INFO);
    return KEEL_OK;
}

keel_err_t demo_bsp_led_init(void)
{
    return g_fake.led_rc;
}

const char *keel_bsp_clock_desc(void)
{
    return "fake clock";
}

const char *keel_bsp_reset_reason(void)
{
    return "fake reset";
}

bool keel_bsp_last_fault(keel_bsp_fault_info_t *out_info)
{
    if (!g_fake.inject_fault)
    {
        return false;
    }
    g_fake.inject_fault = false;
    if (out_info != NULL)
    {
        out_info->type = KEEL_BSP_FAULT_EXCEPTION;
        out_info->owner_fw_id = 2u;
        out_info->pc = 0x08001234u;
        out_info->ra = 0x08001000u;
        out_info->sp = 0x200007C0u;
        out_info->status = 0x01000000u;
        out_info->aux[0] = 0x00010000u;
        out_info->aux[1] = 0x40000000u;
        out_info->aux[2] = 0u;
        out_info->aux[3] = 0u;
        out_info->aux_desc = "mock_cause/mock_addr";
        out_info->err = KEEL_ERR_FAIL;
    }
    return true;
}

void keel_boot_confirm_image(void)
{
    g_fake.confirm_calls++;
}

void keel_bsp_emergency_write(const char *data, size_t len)
{
    KEEL_UNUSED(data);
    KEEL_UNUSED(len);
}

KEEL_NORETURN void keel_bsp_fatal(keel_err_t err)
{
    KEEL_UNUSED(err);
    abort();
}

int main(void)
{
    /* 1. Stage 1 clock failure propagates cleanly */
    g_fake.clock_rc = KEEL_ERR_TIMEOUT;
    TEST_ASSERT(demo_app_startup_stages_1_to_3() == KEEL_ERR_TIMEOUT);
    TEST_ASSERT(g_fake.confirm_calls == 0u);
    g_fake.clock_rc = KEEL_OK;

    /* 2. Stage 1 watchdog failure propagates cleanly */
    g_fake.wdt_rc = KEEL_ERR_STATE;
    TEST_ASSERT(demo_app_startup_stages_1_to_3() == KEEL_ERR_STATE);
    TEST_ASSERT(g_fake.confirm_calls == 0u);
    g_fake.wdt_rc = KEEL_OK;

    /* 3. Stage 2 diagnostic failure propagates cleanly */
    g_fake.diag_rc = KEEL_ERR_IO;
    TEST_ASSERT(demo_app_startup_stages_1_to_3() == KEEL_ERR_IO);
    TEST_ASSERT(g_fake.confirm_calls == 0u);
    g_fake.diag_rc = KEEL_OK;

    /* 4. Stage 3 device failure propagates cleanly after logging Stage 1-2 & prev fault */
    g_fake.led_rc = KEEL_ERR_BUSY;
    g_fake.inject_fault = true;
    g_fake.diag_lines = 0u;
    TEST_ASSERT(demo_app_startup_stages_1_to_3() == KEEL_ERR_BUSY);
    TEST_ASSERT(!g_fake.inject_fault);
    TEST_ASSERT(g_fake.diag_lines >= 6u);
    TEST_ASSERT(g_fake.confirm_calls == 0u);
    g_fake.led_rc = KEEL_OK;

    /* 5. Full Stage 1-3 startup succeeds cleanly and confirms image */
    g_fake.diag_lines = 0u;
    TEST_ASSERT(demo_app_startup_stages_1_to_3() == KEEL_OK);
    TEST_ASSERT(g_fake.diag_lines >= 6u);
    TEST_ASSERT(g_fake.confirm_calls == 1u);

    (void)printf("Demo app startup contract tests passed.\n");
    return 0;
}
