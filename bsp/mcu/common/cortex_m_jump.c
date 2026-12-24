#ifndef KEEL_CMSIS_HEADER
#error "Define KEEL_CMSIS_HEADER via keel_mcu_add_cortex_m() before compiling cortex_m_jump.c"
#endif

#include KEEL_CMSIS_HEADER
#include "bsp/keel_bsp.h"
#include "cortex_m.h"

/* Reason: linker script SRAM boundary symbols */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
extern uint8_t _sram_start[];
extern uint8_t _sram_end[];
/* NOLINTEND(cert-dcl37-c,readability-identifier-naming) */

KEEL_NORETURN void cortex_m_jump_to_image(uint32_t vector_addr)
{
    uint32_t initial_sp = 0u;
    uint32_t reset_handler = 0u;

    /* Validate the target vector table (Cortex-M VTOR requires >= 128 B alignment) before
     * masking IRQs or touching any hardware. */
    if ((vector_addr & 0x7Fu) == 0u)
    {
        initial_sp = *(const uint32_t *)(uintptr_t)vector_addr;
        reset_handler = *(const uint32_t *)(uintptr_t)(vector_addr + 4u);
    }
    if (((vector_addr & 0x7Fu) != 0u) || ((initial_sp & 7u) != 0u) ||
        (initial_sp <= (uint32_t)(uintptr_t)_sram_start) ||
        (initial_sp > (uint32_t)(uintptr_t)_sram_end) || ((reset_handler & 1u) == 0u))
    {
        keel_bsp_fatal(KEEL_ERR_FAIL);
    }

    __disable_irq();

    /* Stop SysTick and clear pending system exceptions */
    SysTick->CTRL = 0u;
    SysTick->LOAD = 0u;
    SysTick->VAL = 0u;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;

    /* Disable and clear all implemented NVIC interrupts (RAZ/WI for unimplemented bits). */
    for (size_t i = 0u; i < KEEL_ARRAY_SIZE(NVIC->ICER); i++)
    {
        NVIC->ICER[i] = 0xFFFFFFFFu;
        NVIC->ICPR[i] = 0xFFFFFFFFu;
    }

    /* Relocate VTOR and restore reset-state MPU, interrupt masks, fault enables, and FPU flags. */
#if defined(__MPU_PRESENT) && (__MPU_PRESENT == 1U)
    MPU->CTRL = 0u;
    __DSB();
    __ISB();
#endif
    SCB->VTOR = vector_addr;
#if defined(__FPU_USED) && (__FPU_USED == 1U)
    FPU->FPCCR &= ~FPU_FPCCR_LSPACT_Msk;
#endif
#if defined(__CORTEX_M) && (__CORTEX_M >= 3U)
    SCB->SHCSR &=
        ~(SCB_SHCSR_USGFAULTENA_Msk | SCB_SHCSR_BUSFAULTENA_Msk | SCB_SHCSR_MEMFAULTENA_Msk);
    __set_BASEPRI(0u);
    __set_FAULTMASK(0u);
#endif
    __set_CONTROL(0u);
    /* Target Reset_Handler expects reset state (PRIMASK=0): enable IRQs before branching. */
    __enable_irq();
    __DSB();
    __ISB();

    /* Atomic register-only MSP switch and branch (avoids -O0 post-MSP stack dereference) */
    __asm volatile("msr msp, %0\n"
                   "dsb\n"
                   "isb\n"
                   "bx  %1\n"
                   :
                   : "r"(initial_sp), "r"(reset_handler)
                   : "memory");

    for (;;)
    {
        __WFI();
    }
}
