#include "board_priv.h"
#include "bsp/bsp_demo_io.h"
#include "core/port.h"

#define BTN_DEBOUNCE_MS 50u

static const uint16_t g_led_pins[] = {
    BOARD_HB_LED_PIN,
    BOARD_ST_LED_PIN,
    BOARD_AL_LED_PIN,
};

static bsp_demo_btn_cb_t g_btn_cb = NULL;
static void *g_btn_ctx = NULL;
static uint32_t g_last_btn_ms = 0u;

keel_err_t bsp_demo_io_init(bsp_demo_btn_cb_t on_button_isr, void *ctx)
{
    gpio_init_type gpio_cfg;
    exint_init_type exint_cfg;

    crm_periph_clock_enable(BOARD_LED_CLK, TRUE);
    /* Active-low LEDs: drive all high (off), then turn status LED on. */
    BOARD_LED_PORT->scr = (uint16_t)(BOARD_HB_LED_PIN | BOARD_ST_LED_PIN | BOARD_AL_LED_PIN);
    BOARD_LED_PORT->clr = BOARD_ST_LED_PIN;

    gpio_default_para_init(&gpio_cfg);
    gpio_cfg.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_cfg.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
    gpio_cfg.gpio_mode = GPIO_MODE_OUTPUT;
    gpio_cfg.gpio_pins = (uint16_t)(BOARD_HB_LED_PIN | BOARD_ST_LED_PIN | BOARD_AL_LED_PIN);
    gpio_cfg.gpio_pull = GPIO_PULL_NONE;
    gpio_init(BOARD_LED_PORT, &gpio_cfg);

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
    nvic_irq_enable(EXINT0_IRQn, BOARD_IRQ_PRIO_BUTTON, 0u);
    return KEEL_OK;
}

void bsp_demo_led_set(bsp_demo_led_t led, bool on)
{
    size_t idx = (size_t)led;

    if (idx >= KEEL_ARRAY_SIZE(g_led_pins))
    {
        return;
    }
    /* Active-low LEDs on AT-START-F437 V1.0. */
    if (on)
    {
        BOARD_LED_PORT->clr = g_led_pins[idx];
    }
    else
    {
        BOARD_LED_PORT->scr = g_led_pins[idx];
    }
}

void bsp_demo_led_toggle(bsp_demo_led_t led)
{
    size_t idx = (size_t)led;

    if (idx >= KEEL_ARRAY_SIZE(g_led_pins))
    {
        return;
    }
    if ((BOARD_LED_PORT->odt & g_led_pins[idx]) != 0u)
    {
        BOARD_LED_PORT->clr = g_led_pins[idx];
    }
    else
    {
        BOARD_LED_PORT->scr = g_led_pins[idx];
    }
}

/* Reason: fixed CMSIS Cortex-M4F IRQ vector name */
void EXINT0_IRQHandler(void)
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
