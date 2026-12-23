#ifndef BSP_BOARDS_DEMO_AT_START_F437_BOARD_PRIV_H
#define BSP_BOARDS_DEMO_AT_START_F437_BOARD_PRIV_H

#include "board.h"
#include "bsp/mcu/demo_at32f437/mcu_port.h"

/* Board-private hardware pinout & IRQ priorities (never included by targets/). */

/* LED2 red (PD13), LED3 yellow (PD14), LED4 green (PD15) — active low on AT-START-F437 */
#define BOARD_LED_PORT GPIOD
#define BOARD_LED_CLK CRM_GPIOD_PERIPH_CLOCK
#define BOARD_HB_LED_PIN GPIO_PINS_13
#define BOARD_ST_LED_PIN GPIO_PINS_14
#define BOARD_AL_LED_PIN GPIO_PINS_15

/* USER button B2 on PA0 (active high, internal pull-down, EXINT0) */
#define BOARD_BTN_PORT GPIOA
#define BOARD_BTN_PIN GPIO_PINS_0
#define BOARD_BTN_CLK CRM_GPIOA_PERIPH_CLOCK

/* NVIC preemption priorities (4-bit group 4; FreeRTOS MAX_SYSCALL = 5) */
#define BOARD_IRQ_PRIO_HARD_RT 2u /* Above BASEPRI syscall ceiling (zero RTOS/log calls) */
#define BOARD_IRQ_PRIO_ADC_DMA 6u /* OS-aware DMA ISR */
#define BOARD_IRQ_PRIO_BUTTON 7u  /* OS-aware EXINT0 ISR */

/* Reason: fixed CMSIS Cortex-M4F IRQ vector names */
void EXINT0_IRQHandler(void);
void DMA1_Channel1_IRQHandler(void);
void TMR7_GLOBAL_IRQHandler(void);

#endif /* BSP_BOARDS_DEMO_AT_START_F437_BOARD_PRIV_H */
