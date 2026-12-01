#include "irq.h"
#include "mcu_port.h"
#include "core/types.h"

#define FAULT_MAGIC 0xFA170002u
#define SRAM_BASE_ADDR 0x20000000u
#define SRAM_END_ADDR 0x20002400u

typedef struct
{
    uint32_t magic;
    uint32_t magic_inv;
    uint32_t type;
    uint32_t pc;
    uint32_t lr;
    uint32_t psr;
    int32_t err;
} fault_record_t;

static fault_record_t g_fault_rec CORE_SECTION(".noinit");

void at32l021_hardfault_save(const uint32_t *frame);

/* Reason: fixed CMSIS interrupt vector name */
void NMI_Handler(void) /* NOLINT(readability-identifier-naming) */
{
    g_fault_rec.magic = FAULT_MAGIC;
    g_fault_rec.magic_inv = ~FAULT_MAGIC;
    g_fault_rec.type = (uint32_t)BSP_FAULT_NMI;
    g_fault_rec.pc = 0u;
    g_fault_rec.lr = 0u;
    g_fault_rec.psr = 0u;
    g_fault_rec.err = (int32_t)KEEL_ERR_FAIL;
    NVIC_SystemReset();
}

void at32l021_hardfault_save(const uint32_t *frame)
{
    uintptr_t addr = (uintptr_t)frame;

    g_fault_rec.magic = FAULT_MAGIC;
    g_fault_rec.magic_inv = ~FAULT_MAGIC;
    g_fault_rec.type = (uint32_t)BSP_FAULT_HARDFAULT;
    g_fault_rec.err = (int32_t)KEEL_ERR_FAIL;

    if ((addr >= SRAM_BASE_ADDR) && (addr <= (SRAM_END_ADDR - 32u)) &&
        ((addr & 3u) == 0u))
    {
        g_fault_rec.lr = frame[5];
        g_fault_rec.pc = frame[6];
        g_fault_rec.psr = frame[7];
    }
    else
    {
        g_fault_rec.lr = 0u;
        g_fault_rec.pc = 0u;
        g_fault_rec.psr = 0u;
    }

    NVIC_SystemReset();
}

/* Reason: extract active stack frame pointer (MSP/PSP) and reset MSP on overflow */
__attribute__((naked)) void
HardFault_Handler(void) /* NOLINT(readability-identifier-naming) */
{
    __asm volatile("movs r0, #4\n"
                   "mov  r1, lr\n"
                   "tst  r0, r1\n"
                   "beq  1f\n"
                   "mrs  r0, psp\n"
                   "b    2f\n"
                   "1:\n"
                   "mrs  r0, msp\n"
                   "2:\n"
                   "ldr  r1, =_estack\n"
                   "msr  msp, r1\n"
                   "b    at32l021_hardfault_save\n");
}

#ifndef KEEL_USE_FREERTOS
/* Reason: fixed CMSIS interrupt vector names */
void SVC_Handler(void) /* NOLINT(readability-identifier-naming) */
{
}

void PendSV_Handler(void) /* NOLINT(readability-identifier-naming) */
{
}
#endif

void at32l021_save_fatal_fault(keel_err_t err, uint32_t lr)
{
    g_fault_rec.magic = FAULT_MAGIC;
    g_fault_rec.magic_inv = ~FAULT_MAGIC;
    g_fault_rec.type = (uint32_t)BSP_FAULT_FATAL;
    g_fault_rec.pc = 0u;
    g_fault_rec.lr = lr;
    g_fault_rec.psr = 0u;
    g_fault_rec.err = (int32_t)err;
}

bool at32l021_consume_last_fault(bsp_fault_info_t *out_info)
{
    if ((g_fault_rec.magic != FAULT_MAGIC) ||
        (g_fault_rec.magic_inv != ~FAULT_MAGIC))
    {
        return false;
    }

    if (out_info != NULL)
    {
        out_info->type = (bsp_fault_type_t)g_fault_rec.type;
        out_info->pc = g_fault_rec.pc;
        out_info->lr = g_fault_rec.lr;
        out_info->psr = g_fault_rec.psr;
        out_info->err = (keel_err_t)g_fault_rec.err;
    }
    g_fault_rec.magic = 0u;
    g_fault_rec.magic_inv = 0u;
    return true;
}
