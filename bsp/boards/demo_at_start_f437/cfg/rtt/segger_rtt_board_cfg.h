#ifndef BSP_BOARDS_DEMO_AT_START_F437_SEGGER_RTT_BOARD_CFG_H
#define BSP_BOARDS_DEMO_AT_START_F437_SEGGER_RTT_BOARD_CFG_H

/* clang-format off */
/* Reason: Align RTT BASEPRI ceiling (0x50, priority 5 on 4-bit NVIC) with FreeRTOS
   configMAX_SYSCALL_INTERRUPT_PRIORITY so pri 0..4 hard-RT ISRs stay unmasked. */
#define BUFFER_SIZE_UP                      (1024)
#define SEGGER_RTT_MAX_INTERRUPT_PRIORITY   (5U << 4)
/* clang-format on */

#endif /* BSP_BOARDS_DEMO_AT_START_F437_SEGGER_RTT_BOARD_CFG_H */
