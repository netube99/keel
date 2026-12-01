#include "mcu_port.h"
#include "hal/time.h"

static void config_uart_pin(gpio_type *port, uint16_t pin,
                            gpio_pins_source_type pin_source,
                            gpio_mux_sel_type mux,
                            crm_periph_clock_type gpio_clk, gpio_pull_type pull)
{
    gpio_init_type gpio_init_struct;

    crm_periph_clock_enable(gpio_clk, TRUE);
    gpio_default_para_init(&gpio_init_struct);
    gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
    gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
    gpio_init_struct.gpio_pins = pin;
    gpio_init_struct.gpio_pull = pull;
    gpio_init(port, &gpio_init_struct);

    gpio_pin_mux_config(port, pin_source, mux);
}

keel_err_t hal_uart_init(const hal_uart_dev_t *dev, uint32_t baudrate)
{
    if ((dev == NULL) || (dev->usart == NULL) || (dev->tx_port == NULL) ||
        (baudrate == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    crm_periph_clock_enable(dev->usart_clk, TRUE);
    config_uart_pin(dev->tx_port, dev->tx_pin, dev->tx_pin_source, dev->tx_mux,
                    dev->tx_gpio_clk, GPIO_PULL_NONE);

    if (dev->rx_port != NULL)
    {
        config_uart_pin(dev->rx_port, dev->rx_pin, dev->rx_pin_source,
                        dev->rx_mux, dev->rx_gpio_clk, GPIO_PULL_UP);
    }

    usart_enable(dev->usart, FALSE);
    usart_interrupt_enable(dev->usart, USART_RDBF_INT, FALSE);
    usart_init(dev->usart, baudrate, USART_DATA_8BITS, USART_STOP_1_BIT);
    usart_transmitter_enable(dev->usart, TRUE);
    if (dev->rx_port != NULL)
    {
        if (dev->rx_rb != NULL)
        {
            ringbuf_clear(dev->rx_rb);
            usart_interrupt_enable(dev->usart, USART_RDBF_INT, TRUE);
        }
        usart_receiver_enable(dev->usart, TRUE);
    }
    usart_enable(dev->usart, TRUE);

    return KEEL_OK;
}

static keel_err_t wait_usart_flag(usart_type *usart, uint32_t flag,
                                  uint32_t start, uint32_t timeout_ms)
{
    while (usart_flag_get(usart, flag) == RESET)
    {
        if ((timeout_ms == 0u) ||
            ((uint32_t)(hal_time_get_ms() - start) >= timeout_ms))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }
    return KEEL_OK;
}

keel_err_t hal_uart_write(const hal_uart_dev_t *dev, const uint8_t *data,
                          size_t len, uint32_t timeout_ms)
{
    uint32_t start = hal_time_get_ms();
    keel_err_t err = KEEL_OK;

    if ((dev == NULL) || (dev->usart == NULL) || (data == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (len == 0u)
    {
        return KEEL_OK;
    }

    for (size_t i = 0u; i < len; i++)
    {
        err = wait_usart_flag(dev->usart, USART_TDBE_FLAG, start, timeout_ms);
        if (err != KEEL_OK)
        {
            return err;
        }
        usart_data_transmit(dev->usart, (uint16_t)data[i]);
    }

    if (timeout_ms == 0u)
    {
        return KEEL_OK;
    }

    return wait_usart_flag(dev->usart, USART_TDC_FLAG, start, timeout_ms);
}

static bool uart_try_read_byte(const hal_uart_dev_t *dev, uint8_t *out_byte)
{
    if (dev->rx_rb != NULL)
    {
        return (ringbuf_pop(dev->rx_rb, out_byte) == KEEL_OK);
    }

    if (usart_flag_get(dev->usart, USART_RDBF_FLAG) != RESET)
    {
        *out_byte = (uint8_t)usart_data_receive(dev->usart);
        return true;
    }

    return false;
}

keel_err_t hal_uart_read(const hal_uart_dev_t *dev, uint8_t *data, size_t len,
                         size_t *out_read, uint32_t timeout_ms)
{
    uint32_t start = 0u;
    size_t count = 0u;

    if (out_read != NULL)
    {
        *out_read = 0u;
    }
    if ((dev == NULL) || (dev->usart == NULL) || (data == NULL) ||
        (out_read == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (dev->rx_port == NULL)
    {
        return KEEL_ERR_NOT_SUPPORTED;
    }
    if (len == 0u)
    {
        return KEEL_OK;
    }

    start = hal_time_get_ms();
    while (count < len)
    {
        uint8_t byte = 0u;
        if (uart_try_read_byte(dev, &byte))
        {
            data[count++] = byte;
            continue;
        }

        if (timeout_ms == 0u)
        {
            *out_read = count;
            return (count > 0u) ? KEEL_OK : KEEL_ERR_TIMEOUT;
        }

        if ((uint32_t)(hal_time_get_ms() - start) >= timeout_ms)
        {
            *out_read = count;
            return KEEL_ERR_TIMEOUT;
        }
    }

    *out_read = count;
    return KEEL_OK;
}

void at32l021_uart_rx_isr(const hal_uart_dev_t *dev)
{
    if ((dev == NULL) || (dev->usart == NULL))
    {
        return;
    }

    if ((usart_flag_get(dev->usart, USART_RDBF_FLAG) != RESET) ||
        (usart_flag_get(dev->usart, USART_ROERR_FLAG) != RESET))
    {
        uint8_t byte = (uint8_t)usart_data_receive(dev->usart);
        if (dev->rx_rb != NULL)
        {
            if (ringbuf_push(dev->rx_rb, byte) != KEEL_OK)
            {
                return;
            }
        }
    }
}
