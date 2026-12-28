#ifndef BSP_MCU_COMMON_SEGGER_RTT_CONF_H
#define BSP_MCU_COMMON_SEGGER_RTT_CONF_H

#if defined(__has_include)
#if __has_include("segger_rtt_board_cfg.h")
#include "segger_rtt_board_cfg.h"
#endif
#endif

/* clang-format off */
/* Reason: SEGGER RTT configuration macros */
#ifndef RTT_USE_ASM
#define RTT_USE_ASM                         0
#endif
/* RTT_USE_ASM 0 skips SEGGER_RTT.h's architecture DMB block; provide the barrier here for
 * out-of-order cores (Cortex-M7 / Armv8-M Mainline) so ring-buffer publishes are ordered. */
#if defined(__ARM_ARCH_7EM__) || defined(__ARM_ARCH_8M_MAIN__) || defined(__ARM_ARCH_8_1M_MAIN__) || \
    defined(__ARM_ARCH_8M_BASE__)
#ifndef RTT__DMB
#define RTT__DMB() __asm volatile("dmb" ::: "memory")
#endif
#endif
#ifndef SEGGER_RTT_MAX_NUM_UP_BUFFERS
#define SEGGER_RTT_MAX_NUM_UP_BUFFERS       (1)
#endif
#ifndef SEGGER_RTT_MAX_NUM_DOWN_BUFFERS
#define SEGGER_RTT_MAX_NUM_DOWN_BUFFERS     (1)
#endif
#ifndef BUFFER_SIZE_UP
#define BUFFER_SIZE_UP                      (512)
#endif
#ifndef BUFFER_SIZE_DOWN
#define BUFFER_SIZE_DOWN                    (16)
#endif
/* Never block when no debugger is attached (prevents watchdog resets) */
#ifndef SEGGER_RTT_MODE_DEFAULT
#define SEGGER_RTT_MODE_DEFAULT             SEGGER_RTT_MODE_NO_BLOCK_SKIP
#endif
/* On ARMv7-M/7E-M/8-M Mainline, use monotonically clamped BASEPRI_MAX (never weakens an outer stricter
 * BASEPRI) with compiler memory clobbers. ISB+DSB after both BASEPRI writes ensure the mask update
 * is observed before subsequent memory accesses and match the FreeRTOS ARM_CM4F/CM7
 * vPortRaiseBASEPRI barrier order. Boards on Cortex-M7 r0p1 that need Erratum 837070's
 * CPSID/CPSIE wrapper can override SEGGER_RTT_LOCK/UNLOCK in segger_rtt_board_cfg.h.
 * ARMv6-M uses vendor PRIMASK locking.
 *
 * NOTE: SEGGER_RTT_MAX_INTERRUPT_PRIORITY is a left-shifted hardware NVIC priority byte
 * (prio << (8 - __NVIC_PRIO_BITS)), matching SEGGER defaults (0x20U = prio 2 on 4-bit NVIC).
 * Boards running FreeRTOS with above-syscall hard-RT ISRs MUST override this in
 * cfg/rtt/segger_rtt_board_cfg.h to match configMAX_SYSCALL_INTERRUPT_PRIORITY so RTT
 * logging never masks above-syscall interrupts. */
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__) || defined(__ARM_ARCH_8M_MAIN__) ||     \
    defined(__ARM_ARCH_8_1M_MAIN__)
#ifndef SEGGER_RTT_MAX_INTERRUPT_PRIORITY
#define SEGGER_RTT_MAX_INTERRUPT_PRIORITY   (0x20U)
#endif
#if !defined(SEGGER_RTT_LOCK) && !defined(SEGGER_RTT_UNLOCK)
#define SEGGER_RTT_LOCK()                                                                          \
    {                                                                                              \
        unsigned int keel_rtt_basepri;                                                             \
        __asm volatile("mrs %0, basepri\n\t"                                                       \
                       "msr basepri_max, %1\n\t"                                                   \
                       "isb\n\t"                                                                  \
                       "dsb\n\t"                                                                  \
                       : "=&r"(keel_rtt_basepri)                                                   \
                       : "r"((unsigned int)(SEGGER_RTT_MAX_INTERRUPT_PRIORITY))                    \
                       : "memory");
#define SEGGER_RTT_UNLOCK()                                                                        \
        __asm volatile("msr basepri, %0\n\t"                                                       \
                       "isb\n\t"                                                                  \
                       "dsb\n\t"                                                                  \
                       : : "r"(keel_rtt_basepri) : "memory");                                   \
    }
#endif
#endif
/* clang-format on */

#endif /* BSP_MCU_COMMON_SEGGER_RTT_CONF_H */
