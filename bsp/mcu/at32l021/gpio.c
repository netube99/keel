#include "mcu_port.h"

keel_err_t hal_gpio_init(const hal_gpio_dev_t *dev)
{
    gpio_init_type gpio_init_struct;

    if ((dev == NULL) || (dev->port == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    crm_periph_clock_enable(dev->crm_clk, TRUE);

    if (dev->mode == GPIO_MODE_OUTPUT)
    {
        if (dev->initial_high)
        {
            dev->port->scr = dev->pin;
        }
        else
        {
            dev->port->clr = dev->pin;
        }
    }

    gpio_default_para_init(&gpio_init_struct);
    gpio_init_struct.gpio_drive_strength = dev->drive;
    gpio_init_struct.gpio_out_type = dev->out_type;
    gpio_init_struct.gpio_mode = dev->mode;
    gpio_init_struct.gpio_pins = dev->pin;
    gpio_init_struct.gpio_pull = dev->pull;
    gpio_init(dev->port, &gpio_init_struct);

    return KEEL_OK;
}

keel_err_t hal_gpio_write(const hal_gpio_dev_t *dev, hal_gpio_level_t level)
{
    if ((dev == NULL) || (dev->port == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (level == HAL_GPIO_LEVEL_HIGH)
    {
        dev->port->scr = dev->pin;
    }
    else
    {
        dev->port->clr = dev->pin;
    }

    return KEEL_OK;
}

keel_err_t hal_gpio_toggle(const hal_gpio_dev_t *dev)
{
    if ((dev == NULL) || (dev->port == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    dev->port->togr = dev->pin;
    return KEEL_OK;
}

keel_err_t hal_gpio_read(const hal_gpio_dev_t *dev, hal_gpio_level_t *out_level)
{
    flag_status bit = RESET;

    if ((dev == NULL) || (dev->port == NULL) || (out_level == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (dev->mode == GPIO_MODE_OUTPUT)
    {
        bit = gpio_output_data_bit_read(dev->port, dev->pin);
    }
    else
    {
        bit = gpio_input_data_bit_read(dev->port, dev->pin);
    }

    *out_level = (bit != RESET) ? HAL_GPIO_LEVEL_HIGH : HAL_GPIO_LEVEL_LOW;
    return KEEL_OK;
}
