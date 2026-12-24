#ifndef BSP_MCU_DEMO_MPS2_MPS2_AN386_H
#define BSP_MCU_DEMO_MPS2_MPS2_AN386_H

#include <stddef.h>
#include <stdint.h>

/* Cortex-M4F processor configuration for ARM MPS2-AN386 (QEMU mps2-an386) */
/* clang-format off */
/* Reason: CMSIS-Core fixed processor configuration macro and IRQn_Type names */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
#define __CM4_REV                 0x0001U
#define __MPU_PRESENT             1U
#define __VTOR_PRESENT            1U
#define __NVIC_PRIO_BITS          3U
#define __Vendor_SysTickConfig    0U
#define __FPU_PRESENT             1U

typedef enum
{
    NonMaskableInt_IRQn   = -14,
    HardFault_IRQn        = -13,
    MemoryManagement_IRQn = -12,
    BusFault_IRQn         = -11,
    UsageFault_IRQn       = -10,
    SVCall_IRQn           = -5,
    DebugMonitor_IRQn     = -4,
    PendSV_IRQn           = -2,
    SysTick_IRQn          = -1,
    UART0RX_IRQn          = 0,
    UART0TX_IRQn          = 1
} IRQn_Type;
/* NOLINTEND(cert-dcl37-c,readability-identifier-naming) */
/* clang-format on */

#include "core_cm4.h"

#define MPS2_CPU_CLOCK_HZ 25000000u
#define MPS2_UART0_BASE 0x40004000u

typedef struct
{
    volatile uint32_t data;
    volatile uint32_t state;
    volatile uint32_t ctrl;
    volatile uint32_t intstatus;
    volatile uint32_t bauddiv;
} mps2_uart_t;

void demo_mps2_uart_init(uint32_t baudrate);
void demo_mps2_uart_write(const char *data, size_t len);

#endif /* BSP_MCU_DEMO_MPS2_MPS2_AN386_H */
