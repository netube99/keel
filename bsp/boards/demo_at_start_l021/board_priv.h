#ifndef BSP_BOARDS_DEMO_AT_START_L021_BOARD_PRIV_H
#define BSP_BOARDS_DEMO_AT_START_L021_BOARD_PRIV_H

#include "board.h"
#include "bsp/mcu/demo_at32l021/mcu_port.h"

/* Board-private hardware pinout & internal helpers (never included by targets/). */

/* LED2 (PF6), LED3 (PF7), LED4 (PB11) — active high on AT-START-L021 V1.0 */
#define BOARD_HB_LED_PORT GPIOF
#define BOARD_HB_LED_PIN GPIO_PINS_6
#define BOARD_HB_LED_CLK CRM_GPIOF_PERIPH_CLOCK

#define BOARD_ST_LED_PORT GPIOF
#define BOARD_ST_LED_PIN GPIO_PINS_7
#define BOARD_ST_LED_CLK CRM_GPIOF_PERIPH_CLOCK

#define BOARD_AL_LED_PORT GPIOB
#define BOARD_AL_LED_PIN GPIO_PINS_11
#define BOARD_AL_LED_CLK CRM_GPIOB_PERIPH_CLOCK

/* USER button B2 on PA0 (active high, internal pull-down, EXINT_LINE_0) */
#define BOARD_BTN_PORT GPIOA
#define BOARD_BTN_PIN GPIO_PINS_0
#define BOARD_BTN_CLK CRM_GPIOA_PERIPH_CLOCK

KEEL_NODISCARD keel_err_t board_clock_resume(void);

/* Reason: fixed CMSIS Cortex-M0+ IRQ vector names */
void EXINT1_0_IRQHandler(void);
void ERTC_IRQHandler(void);

#endif /* BSP_BOARDS_DEMO_AT_START_L021_BOARD_PRIV_H */
