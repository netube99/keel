#include "core/types.h"
#include "mps2_an386.h"

#include <stdint.h>

/* Reason: linker script symbols and standard CMSIS exception handler names */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
extern uint32_t _estack;
extern const uint32_t _sidata[];
extern uint32_t _sdata[];
extern uint32_t _edata[];
extern uint32_t _sbss[];
extern uint32_t _ebss[];

int main(void);

void Default_Handler(void);
void Reset_Handler(void);
void NMI_Handler(void) __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void MemManage_Handler(void) __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void) __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void) __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));

typedef void (*isr_fn_t)(void);

KEEL_USED KEEL_SECTION(".isr_vector") const isr_fn_t g_pfnVectors[16] = {
    (isr_fn_t)(uintptr_t)&_estack,
    Reset_Handler,
    NMI_Handler,
    HardFault_Handler,
    MemManage_Handler,
    BusFault_Handler,
    UsageFault_Handler,
    0,
    0,
    0,
    0,
    SVC_Handler,
    DebugMon_Handler,
    0,
    PendSV_Handler,
    SysTick_Handler,
};

void Default_Handler(void)
{
    for (;;)
    {
        __WFI();
    }
}

void Reset_Handler(void)
{
    const uint32_t *src = _sidata;
    uint32_t *dst = _sdata;

    /* Enable CP10/CP11 full access for Cortex-M4F hard-float ABI. */
    SCB->CPACR |= (0xFu << 20u);
    __DSB();
    __ISB();

    while (dst < _edata)
    {
        *dst = *src;
        dst++;
        src++;
    }
    dst = _sbss;
    while (dst < _ebss)
    {
        *dst = 0u;
        dst++;
    }

    (void)main();
    for (;;)
    {
        __WFI();
    }
}
/* NOLINTEND(cert-dcl37-c,readability-identifier-naming) */
