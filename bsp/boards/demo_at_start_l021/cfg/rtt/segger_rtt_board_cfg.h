#ifndef BSP_BOARDS_DEMO_AT_START_L021_SEGGER_RTT_BOARD_CFG_H
#define BSP_BOARDS_DEMO_AT_START_L021_SEGGER_RTT_BOARD_CFG_H

/* clang-format off */
/* Reason: Shrink RTT up-buffer from default 512 B to 256 B on the 9 KB SRAM AT32L021. */
#define BUFFER_SIZE_UP                      (256)
/* clang-format on */

#endif /* BSP_BOARDS_DEMO_AT_START_L021_SEGGER_RTT_BOARD_CFG_H */
