#include "host_port.h"
#include <stdio.h>

#define HOST_MAX_GPIO 16u

static uint8_t g_gpio_levels[HOST_MAX_GPIO];
static bool g_gpio_inited[HOST_MAX_GPIO];

keel_err_t hal_gpio_init(const hal_gpio_dev_t *dev)
{
    if ((dev == NULL) || (dev->pin_id >= HOST_MAX_GPIO))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    g_gpio_levels[dev->pin_id] = dev->initial_high ? 1u : 0u;
    g_gpio_inited[dev->pin_id] = true;
    return KEEL_OK;
}

keel_err_t hal_gpio_write(const hal_gpio_dev_t *dev, hal_gpio_level_t level)
{
    if ((dev == NULL) || (dev->pin_id >= HOST_MAX_GPIO))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (!g_gpio_inited[dev->pin_id])
    {
        return KEEL_ERR_NOT_INIT;
    }

    g_gpio_levels[dev->pin_id] = (level == HAL_GPIO_LEVEL_HIGH) ? 1u : 0u;
    return KEEL_OK;
}

keel_err_t hal_gpio_toggle(const hal_gpio_dev_t *dev)
{
    if ((dev == NULL) || (dev->pin_id >= HOST_MAX_GPIO))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (!g_gpio_inited[dev->pin_id])
    {
        return KEEL_ERR_NOT_INIT;
    }

    g_gpio_levels[dev->pin_id] ^= 1u;
    return KEEL_OK;
}

keel_err_t hal_gpio_read(const hal_gpio_dev_t *dev, hal_gpio_level_t *out_level)
{
    if ((dev == NULL) || (out_level == NULL) || (dev->pin_id >= HOST_MAX_GPIO))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (!g_gpio_inited[dev->pin_id])
    {
        return KEEL_ERR_NOT_INIT;
    }

    *out_level = (g_gpio_levels[dev->pin_id] != 0u) ? HAL_GPIO_LEVEL_HIGH
                                                    : HAL_GPIO_LEVEL_LOW;
    return KEEL_OK;
}
