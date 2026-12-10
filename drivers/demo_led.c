#include "drivers/demo_led.h"
#include <stddef.h>

static bool demo_led_is_valid(const demo_led_t *led)
{
    return (led != NULL) && (led->ops != NULL) && (led->ops->write != NULL);
}

keel_err_t demo_led_init(demo_led_t *led)
{
    keel_err_t err = KEEL_OK;

    if (!demo_led_is_valid(led))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (led->ops->init != NULL)
    {
        err = led->ops->init(led->ctx);
        if (err != KEEL_OK)
        {
            return err;
        }
    }

    return demo_led_set(led, false);
}

keel_err_t demo_led_set(demo_led_t *led, bool on)
{
    bool level_high = false;
    keel_err_t err = KEEL_OK;

    if (!demo_led_is_valid(led))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    level_high = led->active_low ? (!on) : on;
    err = led->ops->write(led->ctx, level_high);
    if (err == KEEL_OK)
    {
        led->is_on = on;
    }

    return err;
}

keel_err_t demo_led_toggle(demo_led_t *led)
{
    keel_err_t err = KEEL_OK;

    if (!demo_led_is_valid(led))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    if (led->ops->toggle != NULL)
    {
        err = led->ops->toggle(led->ctx);
        if (err == KEEL_OK)
        {
            led->is_on = !led->is_on;
        }
        return err;
    }

    return demo_led_set(led, !led->is_on);
}
