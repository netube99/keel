#ifndef BSP_BOARDS_DEMO_AT_START_F437_FREERTOS_PORT_CFG_H
#define BSP_BOARDS_DEMO_AT_START_F437_FREERTOS_PORT_CFG_H

/* clang-format off */
/* Reason: Cortex-M4F FreeRTOS interrupt priorities (AT32F437 implements 4 NVIC priority bits)
   and direct CMSIS vector mappings required by portable/GCC/ARM_CM4F/port.c. */
/* NOLINTBEGIN(readability-identifier-naming) */
#define configUSE_TICK_HOOK                     1
#define configPRIO_BITS                         4
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY 15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY         (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

#define vPortSVCHandler                         SVC_Handler
#define xPortPendSVHandler                      PendSV_Handler
#define xPortSysTickHandler                     SysTick_Handler
/* NOLINTEND(readability-identifier-naming) */
/* clang-format on */

#endif /* BSP_BOARDS_DEMO_AT_START_F437_FREERTOS_PORT_CFG_H */
