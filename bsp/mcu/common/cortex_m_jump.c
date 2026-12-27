#ifndef KEEL_CMSIS_HEADER
#error "Define KEEL_CMSIS_HEADER via keel_mcu_add_cortex_m() before compiling cortex_m_jump.c"
#endif

#include KEEL_CMSIS_HEADER
#include "bsp/keel_bsp.h"
#include "cortex_m.h"

#if defined(__VTOR_PRESENT) && (__VTOR_PRESENT == 1U)

/* Reason: linker script SRAM boundary symbols */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
extern uint8_t _sram_start[];
extern uint8_t _sram_end[];
/* NOLINTEND(cert-dcl37-c,readability-identifier-naming) */

KEEL_NORETURN void cortex_m_jump_to_image(uint32_t vector_addr)
{
    const uint32_t vtor_align_mask = (1u << SCB_VTOR_TBLOFF_Pos) - 1u;
    const uint32_t zero = 0u;
    uint32_t initial_sp = 0u;
    uint32_t reset_handler = 0u;

    /* Validate target vector table against the core's architectural VTOR.TBLOFF alignment
     * (256 B on CM0+ per ARM DDI 0484; 128 B base on CM3+ per ARM DDI 0403) before masking IRQs. */
    if ((vector_addr & vtor_align_mask) == 0u)
    {
        initial_sp = *(const uint32_t *)(uintptr_t)vector_addr;
        reset_handler = *(const uint32_t *)(uintptr_t)(vector_addr + 4u);
    }
    if (((vector_addr & vtor_align_mask) != 0u) || ((initial_sp & 7u) != 0u) ||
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
    /* Atomic register-only CONTROL/MSP switch, IRQ enable, and branch (safe from PSP or -O0). */
    __DSB();
    __ISB();
    __asm volatile("msr control, %2\n"
                   "isb\n"
                   "msr msp, %0\n"
                   "dsb\n"
                   "isb\n"
                   "cpsie i\n"
                   "isb\n"
                   "bx  %1\n"
                   :
                   : "r"(initial_sp), "r"(reset_handler), "r"(zero)
                   : "memory");

    for (;;)
    {
        __WFI();
    }
}

#endif /* defined(__VTOR_PRESENT) && (__VTOR_PRESENT == 1U) */
