#include "board_priv.h"
#include "bsp/bsp_demo_io.h"
#include "core/port.h"

#define BTN_DEBOUNCE_MS 50u

typedef struct
{
    gpio_type *port;
    uint16_t pin;
    crm_periph_clock_type clk;
} led_pin_t;

static const led_pin_t g_leds[] = {
    {BOARD_HB_LED_PORT, BOARD_HB_LED_PIN, BOARD_HB_LED_CLK},
    {BOARD_ST_LED_PORT, BOARD_ST_LED_PIN, BOARD_ST_LED_CLK},
    {BOARD_AL_LED_PORT, BOARD_AL_LED_PIN, BOARD_AL_LED_CLK},
};

static bsp_demo_btn_cb_t g_btn_cb = NULL;
static void *g_btn_ctx = NULL;
static uint32_t g_last_btn_ms = 0u;

static void led_init_one(const led_pin_t *led, bool on)
{
    gpio_init_type cfg;

    crm_periph_clock_enable(led->clk, TRUE);
    if (on)
    {
        led->port->scr = led->pin;
    }
    else
    {
        led->port->clr = led->pin;
    }

    gpio_default_para_init(&cfg);
    cfg.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    cfg.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
    cfg.gpio_mode = GPIO_MODE_OUTPUT;
    cfg.gpio_pins = led->pin;
    cfg.gpio_pull = GPIO_PULL_NONE;
    gpio_init(led->port, &cfg);
}

keel_err_t bsp_demo_io_init(bsp_demo_btn_cb_t on_button_isr, void *ctx)
{
    gpio_init_type gpio_cfg;
    exint_init_type exint_cfg;

    for (size_t i = 0u; i < KEEL_ARRAY_SIZE(g_leds); i++)
    {
        led_init_one(&g_leds[i], i == (size_t)BSP_DEMO_LED_STATUS);
    }

    g_btn_cb = on_button_isr;
    g_btn_ctx = ctx;

    crm_periph_clock_enable(BOARD_BTN_CLK, TRUE);
    crm_periph_clock_enable(CRM_SCFG_PERIPH_CLOCK, TRUE);

    gpio_default_para_init(&gpio_cfg);
    gpio_cfg.gpio_pins = BOARD_BTN_PIN;
    gpio_cfg.gpio_mode = GPIO_MODE_INPUT;
    gpio_cfg.gpio_pull = GPIO_PULL_DOWN;
    gpio_init(BOARD_BTN_PORT, &gpio_cfg);

    scfg_exint_line_config(SCFG_PORT_SOURCE_GPIOA, SCFG_PINS_SOURCE0);
    exint_default_para_init(&exint_cfg);
    exint_cfg.line_enable = TRUE;
    exint_cfg.line_mode = EXINT_LINE_INTERRUPT;
    exint_cfg.line_select = EXINT_LINE_0;
    exint_cfg.line_polarity = EXINT_TRIGGER_RISING_EDGE;
    exint_init(&exint_cfg);
    exint_flag_clear(EXINT_LINE_0);
    nvic_irq_enable(EXINT1_0_IRQn, 2u, 0u);
    return KEEL_OK;
}

void bsp_demo_led_set(bsp_demo_led_t led, bool on)
{
    size_t idx = (size_t)led;

    if (idx >= KEEL_ARRAY_SIZE(g_leds))
    {
        return;
    }
    if (on)
    {
        g_leds[idx].port->scr = g_leds[idx].pin;
    }
    else
    {
        g_leds[idx].port->clr = g_leds[idx].pin;
    }
}

void bsp_demo_led_toggle(bsp_demo_led_t led)
{
    size_t idx = (size_t)led;

    if (idx < KEEL_ARRAY_SIZE(g_leds))
    {
        g_leds[idx].port->togr = g_leds[idx].pin;
    }
}

/* Reason: fixed CMSIS Cortex-M0+ IRQ vector name */
void EXINT1_0_IRQHandler(void)
{
    if (exint_interrupt_flag_get(EXINT_LINE_0) != RESET)
    {
        uint32_t now_ms = keel_tick_ms();

        exint_flag_clear(EXINT_LINE_0);
        if ((g_btn_cb != NULL) && ((uint32_t)(now_ms - g_last_btn_ms) >= BTN_DEBOUNCE_MS))
        {
            g_last_btn_ms = now_ms;
            g_btn_cb(g_btn_ctx);
        }
    }
}
