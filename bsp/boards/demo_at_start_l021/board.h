#ifndef BSP_BOARDS_DEMO_AT_START_L021_BOARD_H
#define BSP_BOARDS_DEMO_AT_START_L021_BOARD_H

#include "board_memmap.h"
#include "bsp/mcu/demo_at32l021/mcu_port.h"
#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* AT-START-L021 V1.0 hardware pinout */

#define BOARD_TAG "at_start_l021"

/* Diagnostic UART: USART1 TX on PA9 (AT-Link-EZ VCP) */
#define BOARD_DIAG_USART USART1
#define BOARD_DIAG_USART_CLK CRM_USART1_PERIPH_CLOCK
#define BOARD_DIAG_TX_PORT GPIOA
#define BOARD_DIAG_TX_PIN GPIO_PINS_9
#define BOARD_DIAG_TX_PIN_SOURCE GPIO_PINS_SOURCE9
#define BOARD_DIAG_TX_MUX GPIO_MUX_1
#define BOARD_DIAG_TX_GPIO_CLK CRM_GPIOA_PERIPH_CLOCK
#define BOARD_DIAG_BAUDRATE 115200u

/* Heartbeat LED: LED2 on PF6 (active high) */
#define BOARD_HB_LED_PORT GPIOF
#define BOARD_HB_LED_PIN GPIO_PINS_6
#define BOARD_HB_LED_CLK CRM_GPIOF_PERIPH_CLOCK
#define BOARD_HB_LED_ACTIVE_LOW false

/* Status LED: LED3 on PF7 (active high) */
#define BOARD_ST_LED_PORT GPIOF
#define BOARD_ST_LED_PIN GPIO_PINS_7
#define BOARD_ST_LED_CLK CRM_GPIOF_PERIPH_CLOCK
#define BOARD_ST_LED_ACTIVE_LOW false

/** @brief Initialize board LEDs: status LED on, heartbeat LED off. */
KEEL_NODISCARD keel_err_t board_led_init(void);

/** @brief Toggle the heartbeat LED (LED2 on PF6). */
void board_led_heartbeat_toggle(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BOARDS_DEMO_AT_START_L021_BOARD_H */
