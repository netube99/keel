#ifndef BSP_BOARDS_DEMO_AT_START_F437_BOARD_H
#define BSP_BOARDS_DEMO_AT_START_F437_BOARD_H

#include "board_memmap.h"
#include "bsp/mcu/demo_at32f437/mcu_port.h"
#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* AT-START-F437 V1.0 hardware pinout */

#define BOARD_TAG "at_start_f437"

/* Diagnostic UART: USART1 TX on PA9 (AT-Link-EZ VCP) */
#define BOARD_DIAG_USART USART1
#define BOARD_DIAG_USART_CLK CRM_USART1_PERIPH_CLOCK
#define BOARD_DIAG_TX_PORT GPIOA
#define BOARD_DIAG_TX_PIN GPIO_PINS_9
#define BOARD_DIAG_TX_PIN_SOURCE GPIO_PINS_SOURCE9
#define BOARD_DIAG_TX_MUX GPIO_MUX_7
#define BOARD_DIAG_TX_GPIO_CLK CRM_GPIOA_PERIPH_CLOCK
#define BOARD_DIAG_BAUDRATE 115200u

/* Heartbeat LED: LED2 on PD13 (active low on AT-START-F437 V1.0) */
#define BOARD_HB_LED_PORT GPIOD
#define BOARD_HB_LED_PIN GPIO_PINS_13
#define BOARD_HB_LED_CLK CRM_GPIOD_PERIPH_CLOCK
#define BOARD_HB_LED_ACTIVE_LOW true

/* Status LED: LED3 on PD14 (active low on AT-START-F437 V1.0) */
#define BOARD_ST_LED_PORT GPIOD
#define BOARD_ST_LED_PIN GPIO_PINS_14
#define BOARD_ST_LED_CLK CRM_GPIOD_PERIPH_CLOCK
#define BOARD_ST_LED_ACTIVE_LOW true

/** @brief Initialize board LEDs: status LED on, heartbeat LED off. */
KEEL_NODISCARD keel_err_t board_led_init(void);

/** @brief Toggle the heartbeat LED (LED2 on PD13). */
void board_led_heartbeat_toggle(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BOARDS_DEMO_AT_START_F437_BOARD_H */
