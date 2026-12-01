#ifndef HAL_GPIO_H
#define HAL_GPIO_H

#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Opaque static GPIO device descriptor (defined by the MCU/host port).
 */
typedef struct hal_gpio_dev hal_gpio_dev_t;

typedef enum
{
    HAL_GPIO_LEVEL_LOW = 0,
    HAL_GPIO_LEVEL_HIGH = 1,
} hal_gpio_level_t;

/**
 * @brief Initialize a GPIO pin according to its static port descriptor.
 * @param dev Non-NULL pointer to a static const @ref hal_gpio_dev_t instance.
 * @note  Concurrency: Not reentrant for the same pin; call during board/device init.
 * @note  ISR safety: NOT ISR-safe.
 */
CORE_NODISCARD keel_err_t hal_gpio_init(const hal_gpio_dev_t *dev);

/**
 * @brief Drive an output GPIO pin to the specified logic level.
 * @param dev   Non-NULL pointer to a static const @ref hal_gpio_dev_t instance.
 * @param level Target logic level.
 * @note  Concurrency: Atomic register write on MCU; safe across distinct pins.
 * @note  ISR safety: ISR-safe once initialized.
 */
CORE_NODISCARD keel_err_t hal_gpio_write(const hal_gpio_dev_t *dev,
                                         hal_gpio_level_t level);

/**
 * @brief Toggle an output GPIO pin.
 * @param dev Non-NULL pointer to a static const @ref hal_gpio_dev_t instance.
 * @note  Concurrency: Port-dependent (atomic TOGR write on AT32L021); protect if
 *                     shared across ISR & thread on ports without atomic toggle.
 * @note  ISR safety: ISR-safe if not concurrently modified on the same pin.
 */
CORE_NODISCARD keel_err_t hal_gpio_toggle(const hal_gpio_dev_t *dev);

/**
 * @brief Read the current logic level of a GPIO pin.
 * @param dev       Non-NULL pointer to a static const @ref hal_gpio_dev_t instance.
 * @param out_level Non-NULL destination for the sampled logic level.
 * @note  Concurrency: Reentrant.
 * @note  ISR safety: ISR-safe once initialized.
 */
CORE_NODISCARD keel_err_t hal_gpio_read(const hal_gpio_dev_t *dev,
                                        hal_gpio_level_t *out_level);

#ifdef __cplusplus
}
#endif

#endif /* HAL_GPIO_H */
