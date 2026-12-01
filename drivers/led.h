#ifndef DRIVERS_LED_H
#define DRIVERS_LED_H

#include <stdbool.h>
#include "core/err.h"
#include "core/types.h"
#include "hal/gpio.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Static configuration for a polarity-aware status LED instance.
 */
typedef struct
{
    const hal_gpio_dev_t *gpio;
    bool active_low;
} drv_led_cfg_t;

CORE_NODISCARD keel_err_t drv_led_init(const drv_led_cfg_t *led);
CORE_NODISCARD keel_err_t drv_led_set(const drv_led_cfg_t *led, bool on);
CORE_NODISCARD keel_err_t drv_led_toggle(const drv_led_cfg_t *led);

#ifdef __cplusplus
}
#endif

#endif /* DRIVERS_LED_H */
