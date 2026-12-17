#include "board.h"

#include "bsp/keel_bsp.h"
#include "core/log.h"
#include "core/types.h"
#include "cortex_m.h"

#if BOARD_DIAG_USE_RTT
#include "segger_rtt_sink.h"
#endif

/* AT-START-L021 mounts an 8 MHz HEXT crystal: x10 -> 80 MHz (HICK/2 4 MHz x20 fallback) */
static const at32l021_clock_cfg_t g_board_clk_cfg = {
    .use_hext = true,
    .hext_pll_mult = CRM_PLL_MULT_10,
    .hick_div2_pll_mult = CRM_PLL_MULT_20,
    .flash_wait_cycles = FLASH_WAIT_CYCLE_2,
    .ldo_voltage = PWC_LDO_OUTPUT_1V2,
};

static at32l021_clk_src_t g_clk_src = AT32L021_CLK_SRC_HICK_8MHZ;

keel_err_t keel_bsp_clock_init(void)
{
    keel_err_t err = at32l021_port_clock_init(&g_board_clk_cfg, &g_clk_src);

    if (err != KEEL_OK)
    {
        return err;
    }

#ifndef KEEL_USE_FREERTOS
    return cortex_m_systick_init();
#else
    /* FreeRTOS owns SysTick_Handler directly; its port starts the tick timer. */
    return KEEL_OK;
#endif
}

const char *keel_bsp_clock_desc(void)
{
    if (g_clk_src == AT32L021_CLK_SRC_HICK_8MHZ)
    {
        return "HICK 8MHz (reset default)";
    }
    if (g_clk_src == AT32L021_CLK_SRC_HICK_FALLBACK)
    {
        return "HICK/2 4MHz -> PLL 80MHz (HEXT fallback)";
    }
    return "HEXT 8MHz -> PLL 80MHz";
}

#if BOARD_DIAG_USE_UART
static const at32l021_uart_cfg_t g_diag_uart = {
    .usart = BOARD_DIAG_USART,
    .usart_clk = BOARD_DIAG_USART_CLK,
    .tx_port = BOARD_DIAG_TX_PORT,
    .tx_pin = BOARD_DIAG_TX_PIN,
    .tx_pin_source = BOARD_DIAG_TX_PIN_SOURCE,
    .tx_mux = BOARD_DIAG_TX_MUX,
    .tx_gpio_clk = BOARD_DIAG_TX_GPIO_CLK,
};

static bool g_diag_uart_active = false;
#endif

#if BOARD_DIAG_USE_UART && (KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR)
static void board_log_uart_sink(const char *data, size_t len, const void *ctx)
{
    const at32l021_uart_cfg_t *uart = (const at32l021_uart_cfg_t *)ctx;

    if (uart == NULL)
    {
        return;
    }
    if (at32l021_uart_write(uart, (const uint8_t *)data, len, 100u) != KEEL_OK)
    {
        return; /* Drop output on bus timeout: diagnostics must not block the caller. */
    }
}
#endif

#if BOARD_DIAG_USE_UART && BOARD_DIAG_USE_RTT && \
    (KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR)
static void board_log_both_sink(const char *data, size_t len, const void *ctx)
{
    board_log_uart_sink(data, len, ctx);
    bsp_rtt_log_sink(data, len, NULL);
}
#endif

keel_err_t keel_bsp_diag_init(void)
{
#if BOARD_DIAG_USE_UART
    keel_err_t err = at32l021_uart_init(&g_diag_uart, BOARD_DIAG_BAUDRATE);

    if (err != KEEL_OK)
    {
        return err;
    }
    g_diag_uart_active = true;
#endif

#if BOARD_DIAG_USE_RTT
    bsp_rtt_init();
#endif

#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR
#if BOARD_DIAG_USE_UART && BOARD_DIAG_USE_RTT
    keel_log_init(board_log_both_sink, &g_diag_uart);
#elif BOARD_DIAG_USE_RTT
    keel_log_init(bsp_rtt_log_sink, NULL);
#elif BOARD_DIAG_USE_UART
    keel_log_init(board_log_uart_sink, &g_diag_uart);
#else
    keel_log_init(NULL, NULL);
#endif
#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_DEBUG
    keel_log_set_level(KEEL_LOG_LEVEL_DEBUG);
#else
    keel_log_set_level(KEEL_LOG_LEVEL_INFO);
#endif
#endif

    return KEEL_OK;
}

void keel_bsp_emergency_write(const char *data, size_t len)
{
#if BOARD_DIAG_USE_UART
    if (g_diag_uart_active && (data != NULL) && (len > 0u))
    {
        at32l021_uart_write_emergency(&g_diag_uart, (const uint8_t *)data, len);
    }
#endif
#if BOARD_DIAG_USE_RTT
    bsp_rtt_log_sink(data, len, NULL);
#endif
#if !BOARD_DIAG_USE_UART && !BOARD_DIAG_USE_RTT
    KEEL_UNUSED(data);
    KEEL_UNUSED(len);
#endif
}

typedef struct
{
    gpio_type *port;
    uint16_t pin;
    crm_periph_clock_type clk;
    bool active_low;
} board_led_pin_t;

static const board_led_pin_t g_hb_led = {
    .port = BOARD_HB_LED_PORT,
    .pin = BOARD_HB_LED_PIN,
    .clk = BOARD_HB_LED_CLK,
    .active_low = BOARD_HB_LED_ACTIVE_LOW,
};

static const board_led_pin_t g_st_led = {
    .port = BOARD_ST_LED_PORT,
    .pin = BOARD_ST_LED_PIN,
    .clk = BOARD_ST_LED_CLK,
    .active_low = BOARD_ST_LED_ACTIVE_LOW,
};

static void board_led_pin_init(const board_led_pin_t *led, bool on)
{
    gpio_init_type init_cfg;
    bool level_high = (on != led->active_low);

    crm_periph_clock_enable(led->clk, TRUE);
    if (level_high)
    {
        led->port->scr = led->pin;
    }
    else
    {
        led->port->clr = led->pin;
    }

    gpio_default_para_init(&init_cfg);
    init_cfg.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    init_cfg.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
    init_cfg.gpio_mode = GPIO_MODE_OUTPUT;
    init_cfg.gpio_pins = led->pin;
    init_cfg.gpio_pull = GPIO_PULL_NONE;
    gpio_init(led->port, &init_cfg);
}

keel_err_t board_led_init(void)
{
    board_led_pin_init(&g_hb_led, false);
    board_led_pin_init(&g_st_led, true);
    return KEEL_OK;
}

void board_led_heartbeat_toggle(void)
{
    g_hb_led.port->togr = g_hb_led.pin;
}
