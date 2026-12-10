#ifndef DRIVERS_DEMO_LED_H
#define DRIVERS_DEMO_LED_H

#include <stdbool.h>
#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Reference passive driver operations injected by BSP for a status LED.
 * @note  Demo-only reference (isolated under demo_* prefix; never compiled into product targets).
 */
typedef struct
{
    /** Optional hardware initialization callback (may be NULL). */
    keel_err_t (*init)(void *ctx);
    /** Required callback to drive physical output high (true) or low (false). */
    keel_err_t (*write)(void *ctx, bool level_high);
    /** Optional fast hardware toggle callback (may be NULL; falls back to write). */
    keel_err_t (*toggle)(void *ctx);
} demo_led_ops_t;

/**
 * @brief Polarity-aware status LED instance (statically allocated, no heap).
 */
typedef struct
{
    const demo_led_ops_t *ops;
    void *ctx;
    bool active_low;
    bool is_on;
} demo_led_t;

KEEL_NODISCARD keel_err_t demo_led_init(demo_led_t *led);
KEEL_NODISCARD keel_err_t demo_led_set(demo_led_t *led, bool on);
KEEL_NODISCARD keel_err_t demo_led_toggle(demo_led_t *led);

#ifdef __cplusplus
}
#endif

#endif /* DRIVERS_DEMO_LED_H */
