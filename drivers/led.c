#include "drivers/led.h"
#include <stddef.h>

err_t drv_led_init(const drv_led_cfg_t *led)
{
    err_t err = ERR_OK;

    if ((led == NULL) || (led->gpio == NULL))
    {
        return ERR_INVALID_ARG;
    }

    err = hal_gpio_init(led->gpio);
    if (err != ERR_OK)
    {
        return err;
    }

    return drv_led_set(led, false);
}

err_t drv_led_set(const drv_led_cfg_t *led, bool on)
{
    hal_gpio_level_t level = HAL_GPIO_LEVEL_LOW;

    if ((led == NULL) || (led->gpio == NULL))
    {
        return ERR_INVALID_ARG;
    }

    if (led->active_low)
    {
        level = on ? HAL_GPIO_LEVEL_LOW : HAL_GPIO_LEVEL_HIGH;
    }
    else
    {
        level = on ? HAL_GPIO_LEVEL_HIGH : HAL_GPIO_LEVEL_LOW;
    }

    return hal_gpio_write(led->gpio, level);
}

err_t drv_led_toggle(const drv_led_cfg_t *led)
{
    if ((led == NULL) || (led->gpio == NULL))
    {
        return ERR_INVALID_ARG;
    }

    return hal_gpio_toggle(led->gpio);
}
