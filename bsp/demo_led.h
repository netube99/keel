#ifndef BSP_DEMO_LED_H
#define BSP_DEMO_LED_H

#include "core/err.h"
#include "core/types.h"
#include "drivers/demo_led.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Demo-only board contract: initialize demo board LEDs.
 * @note  Isolated under demo_* prefix; product boards never need to implement this.
 */
KEEL_NODISCARD keel_err_t demo_bsp_led_init(void);

/**
 * @brief Demo-only board contract: return the primary heartbeat LED instance.
 * @return Pointer to the heartbeat LED, or NULL on headless boards without one.
 */
demo_led_t *demo_bsp_heartbeat_led(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_DEMO_LED_H */
