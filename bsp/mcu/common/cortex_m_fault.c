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
#define FAULT_STATE_HOOK 0xF017A001u
#define FAULT_STATE_SAVED 0xF017A002u

/* Reason: linker script SRAM boundary symbols */
/* NOLINTBEGIN(readability-identifier-naming) */
extern uint8_t _sram_start[];
extern uint8_t _sram_end[];
/* NOLINTEND(readability-identifier-naming) */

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

static fault_record_t g_fault_rec KEEL_USED KEEL_ALIGNED(64) KEEL_SECTION(".ram_fault");
static volatile uint32_t g_fault_state = 0u;

KEEL_STATIC_ASSERT((uint32_t)KEEL_BSP_FAULT_EXCEPTION == 1u, "HardFault asm expects 1");
KEEL_STATIC_ASSERT((uint32_t)KEEL_BSP_FAULT_NMI == 2u, "NMI asm expects 2");

KEEL_NORETURN void cortex_m_exc_save(const uint32_t *frame, uint32_t fault_type);

KEEL_WEAK void keel_bsp_fault_emergency_hook(void)
{
}

static void fault_enter_emergency(void)
{
    __disable_irq();
#if defined(__FPU_USED) && (__FPU_USED == 1U)
    /* Cancel pending lazy FP state preservation so the emergency hook cannot nest-fault. */
    FPU->FPCCR &= ~FPU_FPCCR_LSPACT_Msk;
    __DSB();
    __ISB();
#endif
    if ((g_fault_state != FAULT_STATE_HOOK) && (g_fault_state != FAULT_STATE_SAVED))
    {
        g_fault_state = FAULT_STATE_HOOK;
        __DSB();
        keel_bsp_fault_emergency_hook();
    }
}

/* Capture CM3+ fault status registers into aux[0..3] on exceptions; zero on CM0+ or FATAL. */
static void fault_record_store(uint32_t type, uint32_t pc, uint32_t lr, uint32_t psr, uint32_t sp,
                               uint32_t line, int32_t err, bool is_exc)
{
    g_fault_rec.magic = 0u;
    g_fault_rec.magic_inv = 0u;
    __DSB();
    g_fault_rec.type = type;
    g_fault_rec.pc = pc;
    g_fault_rec.lr = lr;
    g_fault_rec.psr = psr;
    g_fault_rec.sp = sp;
    g_fault_rec.line = line;
    g_fault_rec.err = err;
    memset(g_fault_rec.aux, 0, sizeof(g_fault_rec.aux));
#if defined(__CORTEX_M) && (__CORTEX_M >= 3U)
    if (is_exc)
    {
        uint32_t cfsr = SCB->CFSR;

        g_fault_rec.aux[0] = cfsr;
        g_fault_rec.aux[1] = SCB->HFSR;
        g_fault_rec.aux[2] = ((cfsr & SCB_CFSR_MMARVALID_Msk) != 0u) ? SCB->MMFAR : 0u;
        g_fault_rec.aux[3] = ((cfsr & SCB_CFSR_BFARVALID_Msk) != 0u) ? SCB->BFAR : 0u;
    }
#else
    KEEL_UNUSED(is_exc);
#endif
    g_fault_rec.magic = FAULT_MAGIC;
    g_fault_rec.magic_inv = ~FAULT_MAGIC;
    g_fault_rec.crc32 = keel_crc32((const uint8_t *)&g_fault_rec, offsetof(fault_record_t, crc32));
    g_fault_state = FAULT_STATE_SAVED;
    __DSB();
}

static KEEL_NORETURN void fault_reset_forever(void)
{
    __DSB();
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

KEEL_NORETURN KEEL_USED void cortex_m_exc_save(const uint32_t *frame, uint32_t fault_type)
{
    uintptr_t addr = (uintptr_t)frame;
    uint32_t pc = 0u;
    uint32_t lr = 0u;
    uint32_t psr = 0u;
    bool frame_valid = false;

    if (g_fault_state == FAULT_STATE_SAVED)
    {
        fault_reset_forever();
    }
    /* Only trust an exception frame that is 4-byte aligned inside usable SRAM and stacked. */
    frame_valid = (addr >= (uintptr_t)_sram_start) && (addr <= ((uintptr_t)_sram_end - 32u)) &&
                  (((uintptr_t)_sram_end - (uintptr_t)_sram_start) >= 32u) && ((addr & 3u) == 0u);
#if defined(__CORTEX_M) && (__CORTEX_M >= 3U)
    {
        uint32_t stack_err = SCB_CFSR_MSTKERR_Msk | SCB_CFSR_STKERR_Msk;

#if defined(__FPU_USED) && (__FPU_USED == 1U)
        /* Lazy FP stack bits are absent from core_cm3.h and meaningless without an FPU. */
        stack_err |= SCB_CFSR_MLSPERR_Msk | SCB_CFSR_LSPERR_Msk;
#endif
        if ((fault_type == (uint32_t)KEEL_BSP_FAULT_EXCEPTION) && ((SCB->CFSR & stack_err) != 0u))
        {
            frame_valid = false;
        }
    }
#endif
    if (frame_valid)
    {
        lr = frame[5];
        pc = frame[6];
        psr = frame[7];
    }
    /* Must stay after frame capture: when entry rescues MSP to _estack, a board emergency
     * hook may consume the old stack region that held the exception frame. */
    fault_enter_emergency();
    fault_record_store(fault_type, pc, lr, psr, (uint32_t)addr, 0u, (int32_t)KEEL_ERR_FAIL, true);
    fault_reset_forever();
}

/* Reason: shared Cortex-M fault prologue; reset MSP only when it left [_fault_stack_floor, _estack]
   so an overflowed or corrupted stack cannot Lockup NMI or HardFault before saving the record.
   The linker defines _fault_stack_floor = _sstack + 512 and asserts min stack >= 640. */
static __attribute__((naked)) KEEL_USED void cortex_m_exc_entry(void)
{
    __asm volatile("cpsid i\n"
#if defined(__FPU_USED) && (__FPU_USED == 1U)
                   "ldr  r2, =0xE000EF34\n"
                   "ldr  r3, [r2]\n"
                   "bic  r3, r3, #1\n"
                   "str  r3, [r2]\n"
                   "dsb  sy\n"
                   "isb  sy\n"
#endif
                   "movs r2, #4\n"
                   "tst  r0, r2\n"
                   "beq  1f\n"
                   "mrs  r0, psp\n"
                   "b    2f\n"
                   "1:   mrs  r0, msp\n"
                   "2:   mrs  r2, msp\n"
                   "ldr  r3, =_fault_stack_floor\n"
                   "cmp  r2, r3\n"
                   "blo  3f\n"
                   "ldr  r3, =_estack\n"
                   "cmp  r2, r3\n"
                   "bls  4f\n"
                   "3:   ldr  r3, =_estack\n"
                   "msr  msp, r3\n"
                   "4:   bl   cortex_m_exc_save\n");
}

/* Reason: Cortex-M NMI vector; pass EXC_RETURN in r0 and type=2 in r1 to shared MSP-safe entry. */
__attribute__((naked)) void NMI_Handler(void)
{
    __asm volatile("movs r1, #2\n"
                   "mov  r0, lr\n"
                   "bl   cortex_m_exc_entry\n");
}

/* Reason: Cortex-M HardFault vector; pass EXC_RETURN in r0 and type=1 in r1 to shared entry. */
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile("movs r1, #1\n"
                   "mov  r0, lr\n"
                   "bl   cortex_m_exc_entry\n");
}

#if defined(__CORTEX_M) && (__CORTEX_M >= 3U)
/* Reason: route CM3+ configurable fault vectors into HardFault_Handler if SHCSR enables them. */
void MemManage_Handler(void) __attribute__((alias("HardFault_Handler")));
void BusFault_Handler(void) __attribute__((alias("HardFault_Handler")));
void UsageFault_Handler(void) __attribute__((alias("HardFault_Handler")));
#endif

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
        memcpy(out_info->aux, g_fault_rec.aux, sizeof(out_info->aux));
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

    if (g_fault_state == FAULT_STATE_SAVED)
    {
        fault_reset_forever();
    }
    fault_enter_emergency();
    fault_record_store((uint32_t)KEEL_BSP_FAULT_FATAL, 0u, caller_lr, 0u, fault_active_sp(), line,
                       (int32_t)KEEL_ERR_FAIL, false);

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

    if (g_fault_state == FAULT_STATE_SAVED)
    {
        fault_reset_forever();
    }
    fault_enter_emergency();
    fault_record_store((uint32_t)KEEL_BSP_FAULT_FATAL, 0u, caller_lr, 0u, fault_active_sp(), 0u,
                       (int32_t)err, false);
    fault_reset_forever();
}
