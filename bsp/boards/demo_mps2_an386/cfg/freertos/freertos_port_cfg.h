#ifndef BSP_BOARDS_DEMO_MPS2_AN386_FREERTOS_PORT_CFG_H
#define BSP_BOARDS_DEMO_MPS2_AN386_FREERTOS_PORT_CFG_H

/* clang-format off */
/* Reason: FreeRTOS Cortex-M4F port configuration macros for MPS2-AN386 (3 NVIC priority bits) */
#define configPRIO_BITS                              3
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY      7
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 4
#define configKERNEL_INTERRUPT_PRIORITY              (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY         (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

#define vPortSVCHandler     SVC_Handler
#define xPortPendSVHandler  PendSV_Handler
#define xPortSysTickHandler SysTick_Handler
/* clang-format on */

#endif /* BSP_BOARDS_DEMO_MPS2_AN386_FREERTOS_PORT_CFG_H */
