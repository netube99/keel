#include "bsp/bsp.h"
#include "board_rev_cfg.h"
#include "core/log.h"
#include "hal/time.h"
#include "host_port.h"

#include <stdio.h>
#include <stdlib.h>

static const hal_uart_dev_t g_diag_uart = {
    .id = 0u,
    .name = "stdout",
};

static const hal_gpio_dev_t g_hb_gpio = {
    .name = "HB_LED",
    .pin_id = BOARD_HB_LED_PIN_ID,
    .initial_high = false,
};

static const hal_gpio_dev_t g_status_gpio = {
    .name = "STATUS_LED",
    .pin_id = BOARD_STATUS_LED_PIN_ID,
    .initial_high = false,
};

static const drv_led_cfg_t g_hb_led = {
    .gpio = &g_hb_gpio,
    .active_low = false,
};

static const drv_led_cfg_t g_status_led = {
    .gpio = &g_status_gpio,
    .active_low = false,
};

keel_err_t bsp_stage1_early_init(void)
{
    return hal_time_init();
}

static void board_log_uart_sink(const char *data, size_t len, const void *ctx)
{
    const hal_uart_dev_t *uart = (const hal_uart_dev_t *)ctx;
    if (uart != NULL)
    {
        if (hal_uart_write(uart, (const uint8_t *)data, len, 100u) != KEEL_OK)
        {
            return;
        }
    }
}

keel_err_t bsp_stage2_diag_init(void)
{
    keel_err_t err = hal_uart_init(&g_diag_uart, BOARD_DIAG_UART_BAUDRATE);
    if (err != KEEL_OK)
    {
        return err;
    }

    log_init(board_log_uart_sink, &g_diag_uart, hal_time_get_ms);
    log_set_level(LOG_LEVEL_INFO);
    return KEEL_OK;
}

keel_err_t bsp_stage3_device_init(void)
{
    keel_err_t err = drv_led_init(&g_hb_led);
    if (err != KEEL_OK)
    {
        return err;
    }

    err = drv_led_init(&g_status_led);
    if (err != KEEL_OK)
    {
        return err;
    }

    return drv_led_set(&g_status_led, true);
}

const drv_led_cfg_t *bsp_heartbeat_led(void)
{
    return &g_hb_led;
}

const char *bsp_clock_desc(void)
{
    return "host monotonic clock";
}

const char *bsp_reset_reason(void)
{
    return "host process";
}

bool bsp_last_fault(bsp_fault_info_t *out_info)
{
    if (out_info != NULL)
    {
        out_info->type = BSP_FAULT_NONE;
        out_info->pc = 0u;
        out_info->lr = 0u;
        out_info->psr = 0u;
        out_info->err = KEEL_OK;
    }
    return false;
}

void bsp_watchdog_kick(void)
{
}

CORE_NORETURN void bsp_fatal(keel_err_t err)
{
    (void)fprintf(stderr, "FATAL: %s (%d)\n", keel_err_str(err), (int)err);
    exit(1);
}
