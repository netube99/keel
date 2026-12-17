#include "bsp/keel_bsp.h"
#include "core/port.h"
#include "mcu_port.h"

#define UART_EMERGENCY_POLL_LIMIT 50000u

static void config_tx_pin(const at32l021_uart_cfg_t *cfg)
{
    gpio_init_type gpio_init_struct;

    crm_periph_clock_enable(cfg->tx_gpio_clk, TRUE);
    gpio_default_para_init(&gpio_init_struct);
    gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
    gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
    gpio_init_struct.gpio_pins = cfg->tx_pin;
    gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
    gpio_init(cfg->tx_port, &gpio_init_struct);

    gpio_pin_mux_config(cfg->tx_port, cfg->tx_pin_source, cfg->tx_mux);
}

/* AHB/APB dividers are 1, so the USART peripheral clock equals the core clock. Program the
   baud divider and 8N1 frame directly: SDK usart_init() pulls crm_clocks_freq_get() and with
   it 64-bit division helpers (__aeabi_uldivmod) into firmware. */
static void config_uart_line(usart_type *usart, uint32_t baudrate)
{
    uint32_t apb_clock = keel_bsp_cpu_clock_hz();
    uint32_t div10 = (apb_clock * 10u) / baudrate;

    if ((div10 % 10u) >= 5u)
    {
        div10 = (div10 / 10u) + 1u;
    }
    else
    {
        div10 = div10 / 10u;
    }

    usart->baudr_bit.div = (uint16_t)div10;
    usart->ctrl1_bit.dbn0 = 0u;
    usart->ctrl1_bit.dbn1 = 0u;
    usart->ctrl2_bit.stopbn = USART_STOP_1_BIT;
}

keel_err_t at32l021_uart_init(const at32l021_uart_cfg_t *cfg, uint32_t baudrate)
{
    if ((cfg == NULL) || (cfg->usart == NULL) || (cfg->tx_port == NULL) || (baudrate == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    crm_periph_clock_enable(cfg->usart_clk, TRUE);
    config_tx_pin(cfg);

    usart_enable(cfg->usart, FALSE);
    config_uart_line(cfg->usart, baudrate);
    usart_transmitter_enable(cfg->usart, TRUE);
    usart_enable(cfg->usart, TRUE);

    return KEEL_OK;
}

static keel_err_t wait_usart_flag(usart_type *usart, uint32_t flag, uint32_t start_ms,
                                  uint32_t timeout_ms)
{
    while (usart_flag_get(usart, flag) == RESET)
    {
        if (keel_tick_elapsed(start_ms, timeout_ms))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }
    return KEEL_OK;
}

keel_err_t at32l021_uart_write(const at32l021_uart_cfg_t *cfg, const uint8_t *data, size_t len,
                               uint32_t timeout_ms)
{
    uint32_t start_ms = keel_tick_ms();
    keel_err_t err = KEEL_OK;

    if ((cfg == NULL) || (cfg->usart == NULL) || (data == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (len == 0u)
    {
        return KEEL_OK;
    }

    for (size_t i = 0u; i < len; i++)
    {
        err = wait_usart_flag(cfg->usart, USART_TDBE_FLAG, start_ms, timeout_ms);
        if (err != KEEL_OK)
        {
            return err;
        }
        usart_data_transmit(cfg->usart, (uint16_t)data[i]);
    }

    if (timeout_ms == 0u)
    {
        return KEEL_OK;
    }

    return wait_usart_flag(cfg->usart, USART_TDC_FLAG, start_ms, timeout_ms);
}

void at32l021_uart_write_emergency(const at32l021_uart_cfg_t *cfg, const uint8_t *data, size_t len)
{
    if ((cfg == NULL) || (cfg->usart == NULL) || (data == NULL) || (len == 0u))
    {
        return;
    }

    for (size_t i = 0u; i < len; i++)
    {
        uint32_t polls = UART_EMERGENCY_POLL_LIMIT;
        while ((usart_flag_get(cfg->usart, USART_TDBE_FLAG) == RESET) && (polls > 0u))
        {
            polls--;
        }
        if (polls == 0u)
        {
            return;
        }
        usart_data_transmit(cfg->usart, (uint16_t)data[i]);
    }

    {
        uint32_t polls = UART_EMERGENCY_POLL_LIMIT;
        while ((usart_flag_get(cfg->usart, USART_TDC_FLAG) == RESET) && (polls > 0u))
        {
            polls--;
        }
    }
}
