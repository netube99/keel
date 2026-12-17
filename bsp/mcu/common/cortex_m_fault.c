#ifndef KEEL_CMSIS_HEADER
#error "Define KEEL_CMSIS_HEADER via keel_mcu_add_cortex_m() before compiling cortex_m_fault.c"
#endif

#include KEEL_CMSIS_HEADER
#include "bsp/keel_bsp.h"
#include "cortex_m.h"
#include "core/assert.h"
#include "core/crc.h"
#include "core/types.h"

#include <stddef.h>
#include <string.h>

#define FAULT_MAGIC 0xFA170005u

/* Reason: linker script SRAM boundary symbols */
/* NOLINTBEGIN(cert-dcl37-c,readability-identifier-naming) */
extern uint8_t _sram_start[];
extern uint8_t _sram_end[];
/* NOLINTEND(cert-dcl37-c,readability-identifier-naming) */

/* CRC32-sealed record pinned in the top-of-SRAM `.ram_fault` section across resets */
typedef struct
{
    uint32_t magic;
    uint32_t magic_inv;
    uint32_t type;
    uint32_t pc;
    uint32_t lr;
    uint32_t psr;
    uint32_t sp;
    uint32_t line;
    int32_t err;
    uint32_t aux[KEEL_BSP_FAULT_AUX_COUNT];
    uint32_t crc32;
} fault_record_t;

KEEL_STATIC_ASSERT(sizeof(fault_record_t) <= 64u, "fault_record_t must fit inside 64 B RAM_FAULT");

static fault_record_t g_fault_rec KEEL_USED KEEL_SECTION(".ram_fault");

void cortex_m_hardfault_save(const uint32_t *frame);
void cortex_m_nmi_save(const uint32_t *frame);

KEEL_WEAK void keel_bsp_fault_emergency_hook(void)
{
}

/* ARMv6-M exposes no configurable fault status registers; aux[] stays zero for future ports. */
static void fault_record_store(uint32_t type, uint32_t pc, uint32_t lr, uint32_t psr, uint32_t sp,
                               uint32_t line, int32_t err)
{
    g_fault_rec = (fault_record_t){0};
    g_fault_rec.type = type;
    g_fault_rec.pc = pc;
    g_fault_rec.lr = lr;
    g_fault_rec.psr = psr;
    g_fault_rec.sp = sp;
    g_fault_rec.line = line;
    g_fault_rec.err = err;
    g_fault_rec.magic = FAULT_MAGIC;
    g_fault_rec.magic_inv = ~FAULT_MAGIC;
    g_fault_rec.crc32 = keel_crc32((const uint8_t *)&g_fault_rec, offsetof(fault_record_t, crc32));
    __DSB();
}

static KEEL_NORETURN void fault_reset_forever(void)
{
    NVIC_SystemReset();
    for (;;)
    {
        __WFI();
    }
}

static uint32_t fault_active_sp(void)
{
    return ((__get_CONTROL() & 2u) != 0u) ? __get_PSP() : __get_MSP();
}

KEEL_USED void cortex_m_nmi_save(const uint32_t *frame)
{
    uintptr_t addr = (uintptr_t)frame;
    uint32_t pc = 0u;
    uint32_t lr = 0u;
    uint32_t psr = 0u;

    __disable_irq();
    keel_bsp_fault_emergency_hook();
    /* Only trust an exception frame that is 4-byte aligned inside usable SRAM. */
    if ((addr >= (uintptr_t)_sram_start) && (addr <= ((uintptr_t)_sram_end - 32u)) &&
        (((uintptr_t)_sram_end - (uintptr_t)_sram_start) >= 32u) && ((addr & 3u) == 0u))
    {
        lr = frame[5];
        pc = frame[6];
        psr = frame[7];
    }
    fault_record_store((uint32_t)KEEL_BSP_FAULT_NMI, pc, lr, psr, (uint32_t)addr, 0u,
                       (int32_t)KEEL_ERR_FAIL);
    fault_reset_forever();
}

/* Reason: Cortex-M NMI vector; capture the stacked frame like HardFault without touching MSP. */
__attribute__((naked)) void NMI_Handler(void)
{
    __asm volatile("movs r0, #4\n"
                   "mov  r1, lr\n"
                   "tst  r0, r1\n"
                   "beq  1f\n"
                   "mrs  r0, psp\n"
                   "b    2f\n"
                   "1:   mrs  r0, msp\n"
                   "2:   b    cortex_m_nmi_save\n");
}

KEEL_USED void cortex_m_hardfault_save(const uint32_t *frame)
{
    uintptr_t addr = (uintptr_t)frame;
    uint32_t pc = 0u;
    uint32_t lr = 0u;
    uint32_t psr = 0u;

    __disable_irq();
    keel_bsp_fault_emergency_hook();
    /* Only trust an exception frame that is 4-byte aligned inside usable SRAM. */
    if ((addr >= (uintptr_t)_sram_start) && (addr <= ((uintptr_t)_sram_end - 32u)) &&
        (((uintptr_t)_sram_end - (uintptr_t)_sram_start) >= 32u) && ((addr & 3u) == 0u))
    {
        lr = frame[5];
        pc = frame[6];
        psr = frame[7];
    }
    fault_record_store((uint32_t)KEEL_BSP_FAULT_EXCEPTION, pc, lr, psr, (uint32_t)addr, 0u,
                       (int32_t)KEEL_ERR_FAIL);
    fault_reset_forever();
}

/* Reason: Cortex-M exception vector; reset MSP only when it left [sstack+256, estack] so an
   overflowed or corrupted stack still yields a persisting fault record. */
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile("movs r0, #4\n"
                   "mov  r1, lr\n"
                   "tst  r0, r1\n"
                   "beq  1f\n"
                   "mrs  r0, psp\n"
                   "b    2f\n"
                   "1:   mrs  r0, msp\n"
                   "2:   mrs  r1, msp\n"
                   "ldr  r2, =_sstack + 256\n"
                   "cmp  r1, r2\n"
                   "blo  3f\n"
                   "ldr  r2, =_estack\n"
                   "cmp  r1, r2\n"
                   "bls  4f\n"
                   "3:   ldr  r2, =_estack\n"
                   "msr  msp, r2\n"
                   "4:   b    cortex_m_hardfault_save\n");
}

static bool fault_read_impl(keel_bsp_fault_info_t *out_info, bool clear_record)
{
    bool valid = ((g_fault_rec.magic == FAULT_MAGIC) && (g_fault_rec.magic_inv == ~FAULT_MAGIC) &&
                  (g_fault_rec.crc32 ==
                   keel_crc32((const uint8_t *)&g_fault_rec, offsetof(fault_record_t, crc32))));

    if (valid && (out_info != NULL))
    {
        out_info->type = (keel_bsp_fault_type_t)g_fault_rec.type;
        out_info->line = g_fault_rec.line;
        out_info->pc = g_fault_rec.pc;
        out_info->ra = g_fault_rec.lr;
        out_info->sp = g_fault_rec.sp;
        out_info->status = g_fault_rec.psr;
        for (uint32_t i = 0u; i < KEEL_BSP_FAULT_AUX_COUNT; i++)
        {
            out_info->aux[i] = g_fault_rec.aux[i];
        }
        out_info->err = (keel_err_t)g_fault_rec.err;
    }

    if (clear_record)
    {
        g_fault_rec.magic = 0u;
        g_fault_rec.magic_inv = 0u;
        g_fault_rec.crc32 = 0u;
        __DSB();
    }
    return valid;
}

bool keel_bsp_peek_fault(keel_bsp_fault_info_t *out_info)
{
    return fault_read_impl(out_info, false);
}

bool keel_bsp_last_fault(keel_bsp_fault_info_t *out_info)
{
    return fault_read_impl(out_info, true);
}

static void assert_write_decimal(uint32_t value)
{
    char digits[10];
    size_t pos = sizeof(digits);

    do
    {
        digits[--pos] = (char)('0' + (int)(value % 10u));
        value /= 10u;
    } while (value != 0u);
    keel_bsp_emergency_write(&digits[pos], sizeof(digits) - pos);
}

KEEL_NORETURN void keel_assert_fail(const char *file, uint32_t line)
{
    uint32_t caller_lr = (uint32_t)(uintptr_t)__builtin_return_address(0);

    __disable_irq();
    keel_bsp_fault_emergency_hook();
    fault_record_store((uint32_t)KEEL_BSP_FAULT_FATAL, 0u, caller_lr, 0u, fault_active_sp(), line,
                       (int32_t)KEEL_ERR_FAIL);

    keel_bsp_emergency_write("ASSERT ", 7u);
    if (file != NULL)
    {
        keel_bsp_emergency_write(file, strlen(file));
    }
    keel_bsp_emergency_write(":", 1u);
    assert_write_decimal(line);
    keel_bsp_emergency_write("\r\n", 2u);
    fault_reset_forever();
}

KEEL_NORETURN void keel_bsp_fatal(keel_err_t err)
{
    uint32_t caller_lr = (uint32_t)(uintptr_t)__builtin_return_address(0);

    __disable_irq();
    keel_bsp_fault_emergency_hook();
    fault_record_store((uint32_t)KEEL_BSP_FAULT_FATAL, 0u, caller_lr, 0u, fault_active_sp(), 0u,
                       (int32_t)err);
    fault_reset_forever();
}
