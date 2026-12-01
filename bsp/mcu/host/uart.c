#include "host_port.h"
#include "core/types.h"
#include "hal/time.h"

#include <stdio.h>

err_t hal_uart_init(const hal_uart_dev_t *dev, uint32_t baudrate)
{
    UNUSED(baudrate);
    if (dev == NULL)
    {
        return ERR_INVALID_ARG;
    }
    if (dev->rx_rb != NULL)
    {
        ringbuf_clear(dev->rx_rb);
    }
    return ERR_OK;
}

err_t hal_uart_write(const hal_uart_dev_t *dev, const uint8_t *data, size_t len,
                     uint32_t timeout_ms)
{
    UNUSED(timeout_ms);
    if ((dev == NULL) || (data == NULL))
    {
        return ERR_INVALID_ARG;
    }
    if (len == 0u)
    {
        return ERR_OK;
    }

    (void)fwrite(data, 1u, len, stdout);
    (void)fflush(stdout);
    return ERR_OK;
}

err_t hal_uart_read(const hal_uart_dev_t *dev, uint8_t *data, size_t len,
                    size_t *out_read, uint32_t timeout_ms)
{
    size_t count = 0u;
    uint32_t start = 0u;

    if (out_read != NULL)
    {
        *out_read = 0u;
    }
    if ((dev == NULL) || (data == NULL) || (out_read == NULL))
    {
        return ERR_INVALID_ARG;
    }
    if (dev->rx_rb == NULL)
    {
        return ERR_NOT_SUPPORTED;
    }
    if (len == 0u)
    {
        return ERR_OK;
    }

    start = hal_time_get_ms();
    while (count < len)
    {
        uint8_t byte = 0u;
        if (ringbuf_pop(dev->rx_rb, &byte) == ERR_OK)
        {
            data[count++] = byte;
            continue;
        }

        if (timeout_ms == 0u)
        {
            *out_read = count;
            return (count > 0u) ? ERR_OK : ERR_TIMEOUT;
        }

        if ((uint32_t)(hal_time_get_ms() - start) >= timeout_ms)
        {
            *out_read = count;
            return ERR_TIMEOUT;
        }
        hal_time_delay_ms(1u);
    }

    *out_read = count;
    return ERR_OK;
}
