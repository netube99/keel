#ifndef BSP_BSP_DEMO_IO_H
#define BSP_BSP_DEMO_IO_H

#include <stdbool.h>
#include <stdint.h>

#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Cross-board, vendor-SDK-free contract for simple board UI & on-chip ADC.
 *
 * Simple board GPIOs and MCU-internal peripherals stay in `bsp/` rather than being
 * wrapped behind ceremonial `drivers/` `*_ops_t` vtables.
 */
typedef enum
{
    BSP_DEMO_LED_HEARTBEAT = 0,
    BSP_DEMO_LED_STATUS = 1,
    BSP_DEMO_LED_ALERT = 2,
} bsp_demo_led_t;

typedef struct
{
    uint16_t vdd_mv;   /* Supply voltage estimated from internal Vintrv (mV) */
    uint16_t vref_lsb; /* Raw 12-bit Vintrv reading (ADC_CHANNEL_17) */
    uint16_t vssa_lsb; /* Raw 12-bit VSSA ground rail reading (ADC_CHANNEL_16) */
    uint16_t vdda_lsb; /* Raw 12-bit VDDA supply rail reading (ADC_CHANNEL_18) */
} bsp_demo_adc_diag_t;

typedef void (*bsp_demo_btn_cb_t)(void *ctx);

/** @brief Initialize board LEDs and optional USER button EXTI callback (ISR context). */
KEEL_NODISCARD keel_err_t bsp_demo_io_init(bsp_demo_btn_cb_t on_button_isr, void *ctx);

/** @brief Drive a board LED on or off. */
void bsp_demo_led_set(bsp_demo_led_t led, bool on);

/** @brief Toggle a board LED. */
void bsp_demo_led_toggle(bsp_demo_led_t led);

/** @brief Initialize on-chip ADC for on-demand rail/Vintrv sampling (baremetal). */
KEEL_NODISCARD keel_err_t bsp_demo_adc_init(void);

/** @brief Perform one bounded-timeout on-chip ADC sample, powering ADC down afterward. */
KEEL_NODISCARD keel_err_t bsp_demo_adc_sample(bsp_demo_adc_diag_t *out_diag, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BSP_DEMO_IO_H */
