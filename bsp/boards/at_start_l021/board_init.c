#include "bsp/bsp.h"
#include "irq.h"
#include "mcu_port.h"
#include "board_rev_cfg.h"
#include "core/log.h"
#include "core/osal.h"

#ifndef BOARD_DIAG_USE_UART
#define BOARD_DIAG_USE_UART 1
#endif

#ifndef BOARD_DIAG_USE_RTT
#define BOARD_DIAG_USE_RTT 0
#endif

#if BOARD_DIAG_USE_RTT
#include "segger_rtt_sink.h"
#endif

typedef struct
{
    gpio_type *port;
    uint16_t pin;
    crm_periph_clock_type clk;
    bool initial_high;
} board_led_pin_t;

#if BOARD_DIAG_USE_UART
static const at32l021_uart_cfg_t g_diag_uart = {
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
};
#endif

static board_led_pin_t g_hb_led_pin = {
    .port = BOARD_HB_LED_PORT,
    .pin = BOARD_HB_LED_PIN,
    .clk = BOARD_HB_LED_CLK,
    .initial_high = BOARD_HB_LED_ACTIVE_LOW,
};

static board_led_pin_t g_st_led_pin = {
    .port = BOARD_ST_LED_PORT,
    .pin = BOARD_ST_LED_PIN,
    .clk = BOARD_ST_LED_CLK,
    .initial_high = BOARD_ST_LED_ACTIVE_LOW,
};

static keel_err_t board_led_pin_init(void *ctx)
{
    const board_led_pin_t *pin = (const board_led_pin_t *)ctx;
    gpio_init_type init_cfg;

    if ((pin == NULL) || (pin->port == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    crm_periph_clock_enable(pin->clk, TRUE);
    if (pin->initial_high)
    {
        pin->port->scr = pin->pin;
    }
    else
    {
        pin->port->clr = pin->pin;
    }

    gpio_default_para_init(&init_cfg);
    init_cfg.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    init_cfg.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
    init_cfg.gpio_mode = GPIO_MODE_OUTPUT;
    init_cfg.gpio_pins = pin->pin;
    init_cfg.gpio_pull = GPIO_PULL_NONE;
    gpio_init(pin->port, &init_cfg);
    return KEEL_OK;
}

static keel_err_t board_led_pin_write(void *ctx, bool level_high)
{
    const board_led_pin_t *pin = (const board_led_pin_t *)ctx;

    if ((pin == NULL) || (pin->port == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (level_high)
    {
        pin->port->scr = pin->pin;
    }
    else
    {
        pin->port->clr = pin->pin;
    }
    return KEEL_OK;
}

static keel_err_t board_led_pin_toggle(void *ctx)
{
    const board_led_pin_t *pin = (const board_led_pin_t *)ctx;

    if ((pin == NULL) || (pin->port == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    pin->port->togr = pin->pin;
    return KEEL_OK;
}

static const drv_led_ops_t g_board_led_ops = {
    .init = board_led_pin_init,
    .write = board_led_pin_write,
    .toggle = board_led_pin_toggle,
};

static drv_led_t g_hb_led = {
    .ops = &g_board_led_ops,
    .ctx = &g_hb_led_pin,
    .active_low = BOARD_HB_LED_ACTIVE_LOW,
    .is_on = false,
};

static drv_led_t g_st_led = {
    .ops = &g_board_led_ops,
    .ctx = &g_st_led_pin,
    .active_low = BOARD_ST_LED_ACTIVE_LOW,
    .is_on = false,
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

    return at32l021_port_time_init();
}

#if BOARD_DIAG_USE_UART
static void board_log_uart_sink(const char *data, size_t len, const void *ctx)
{
    const at32l021_uart_cfg_t *uart = (const at32l021_uart_cfg_t *)ctx;
    if (uart != NULL)
    {
        if (at32l021_uart_write(uart, (const uint8_t *)data, len, 100u) !=
            KEEL_OK)
        {
            return;
        }
    }
}
#endif

#if BOARD_DIAG_USE_UART && BOARD_DIAG_USE_RTT
static void board_log_both_sink(const char *data, size_t len, const void *ctx)
{
    board_log_uart_sink(data, len, ctx);
    bsp_rtt_log_sink(data, len, NULL);
}
#endif

keel_err_t bsp_stage2_diag_init(void)
{
#if BOARD_DIAG_USE_UART
    keel_err_t err = at32l021_uart_init(&g_diag_uart, BOARD_DIAG_UART_BAUDRATE);
    if (err != KEEL_OK)
    {
        return err;
    }
#endif

#if BOARD_DIAG_USE_RTT
    bsp_rtt_init();
#endif

#if BOARD_DIAG_USE_UART && BOARD_DIAG_USE_RTT
    log_init(board_log_both_sink, &g_diag_uart, osal_get_tick_ms);
#elif BOARD_DIAG_USE_RTT
    log_init(bsp_rtt_log_sink, NULL, osal_get_tick_ms);
#else
    log_init(board_log_uart_sink, &g_diag_uart, osal_get_tick_ms);
#endif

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

drv_led_t *bsp_heartbeat_led(void)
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

void bsp_emergency_write(const char *data, size_t len)
{
#if BOARD_DIAG_USE_UART
    at32l021_uart_write_emergency(&g_diag_uart, (const uint8_t *)data, len);
#endif
#if BOARD_DIAG_USE_RTT
    bsp_rtt_log_sink(data, len, NULL);
#endif
#if !BOARD_DIAG_USE_UART && !BOARD_DIAG_USE_RTT
    UNUSED(data);
    UNUSED(len);
#endif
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
