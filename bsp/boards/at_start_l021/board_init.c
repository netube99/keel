#include "bsp/bsp.h"
#include "irq.h"
#include "mcu_port.h"
#include "board_rev_cfg.h"
#include "core/log.h"
#include "hal/time.h"

static const hal_uart_dev_t g_diag_uart = {
    .usart = BOARD_DIAG_USART,
    .usart_clk = BOARD_DIAG_USART_CLK,
    .tx_port = BOARD_DIAG_TX_PORT,
    .tx_pin = BOARD_DIAG_TX_PIN,
    .tx_pin_source = BOARD_DIAG_TX_PIN_SOURCE,
    .tx_mux = BOARD_DIAG_TX_MUX,
    .tx_gpio_clk = BOARD_DIAG_TX_GPIO_CLK,
    .rx_port = BOARD_DIAG_RX_PORT,
    .rx_pin = BOARD_DIAG_RX_PIN,
    .rx_pin_source = BOARD_DIAG_RX_PIN_SOURCE,
    .rx_mux = BOARD_DIAG_RX_MUX,
    .rx_gpio_clk = BOARD_DIAG_RX_GPIO_CLK,
    .rx_rb = NULL,
};

static const hal_gpio_dev_t g_hb_gpio = {
    .port = BOARD_HB_LED_PORT,
    .pin = BOARD_HB_LED_PIN,
    .crm_clk = BOARD_HB_LED_CLK,
    .mode = GPIO_MODE_OUTPUT,
    .pull = GPIO_PULL_NONE,
    .out_type = GPIO_OUTPUT_PUSH_PULL,
    .drive = GPIO_DRIVE_STRENGTH_STRONGER,
    .initial_high = BOARD_HB_LED_ACTIVE_LOW,
};

static const hal_gpio_dev_t g_st_gpio = {
    .port = BOARD_ST_LED_PORT,
    .pin = BOARD_ST_LED_PIN,
    .crm_clk = BOARD_ST_LED_CLK,
    .mode = GPIO_MODE_OUTPUT,
    .pull = GPIO_PULL_NONE,
    .out_type = GPIO_OUTPUT_PUSH_PULL,
    .drive = GPIO_DRIVE_STRENGTH_STRONGER,
    .initial_high = BOARD_ST_LED_ACTIVE_LOW,
};

static const drv_led_cfg_t g_hb_led = {
    .gpio = &g_hb_gpio,
    .active_low = BOARD_HB_LED_ACTIVE_LOW,
};

static const drv_led_cfg_t g_st_led = {
    .gpio = &g_st_gpio,
    .active_low = BOARD_ST_LED_ACTIVE_LOW,
};

static at32l021_clk_src_t g_clk_src = AT32L021_CLK_SRC_HEXT;
static uint32_t g_reset_ctrlsts = 0u;

keel_err_t bsp_stage1_early_init(void)
{
    keel_err_t err = KEEL_OK;

    g_reset_ctrlsts = CRM->ctrlsts;
    CRM->ctrlsts_bit.rstfc = TRUE;

    err = at32l021_port_clock_init_80mhz(&g_clk_src);
    if (err != KEEL_OK)
    {
        return err;
    }

    /* Enable independent watchdog (~2 s timeout at ~40 kHz LICK / 64) */
    wdt_register_write_enable(TRUE);
    wdt_divider_set(WDT_CLK_DIV_64);
    wdt_reload_value_set(1250u);
    wdt_counter_reload();
    wdt_enable();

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

    err = drv_led_init(&g_st_led);
    if (err != KEEL_OK)
    {
        return err;
    }

    return drv_led_set(&g_st_led, true);
}

const drv_led_cfg_t *bsp_heartbeat_led(void)
{
    return &g_hb_led;
}

const char *bsp_clock_desc(void)
{
    if (g_clk_src == AT32L021_CLK_SRC_HICK_FALLBACK)
    {
        return "HICK/2 4MHz -> PLL 80MHz (HEXT fallback)";
    }
    return "HEXT 8MHz -> PLL 80MHz";
}

const char *bsp_reset_reason(void)
{
    if ((g_reset_ctrlsts & (1u << 29u)) != 0u)
    {
        return "WDT";
    }
    if ((g_reset_ctrlsts & (1u << 30u)) != 0u)
    {
        return "WWDT";
    }
    if ((g_reset_ctrlsts & (1u << 28u)) != 0u)
    {
        return "SW";
    }
    if ((g_reset_ctrlsts & (1u << 27u)) != 0u)
    {
        return "POR";
    }
    if ((g_reset_ctrlsts & (1u << 26u)) != 0u)
    {
        return "NRST";
    }
    if ((g_reset_ctrlsts & (1u << 31u)) != 0u)
    {
        return "LOW_PWR";
    }
    return "UNKNOWN";
}

bool bsp_last_fault(bsp_fault_info_t *out_info)
{
    return at32l021_consume_last_fault(out_info);
}

void bsp_watchdog_kick(void)
{
    wdt_counter_reload();
}

CORE_NORETURN void bsp_fatal(keel_err_t err)
{
    uint32_t caller_lr = (uint32_t)(uintptr_t)__builtin_return_address(0);

    __disable_irq();
    at32l021_save_fatal_fault(err, caller_lr);
    NVIC_SystemReset();
    for (;;)
    {
        __WFI();
    }
}
