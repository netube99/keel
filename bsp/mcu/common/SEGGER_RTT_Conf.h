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
/* On ARMv7-M/7E-M, use monotonically clamped BASEPRI_MAX (never weakens an outer stricter
 * BASEPRI) with memory barriers. ARMv6-M uses vendor PRIMASK locking. */
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__)
#ifndef SEGGER_RTT_MAX_INTERRUPT_PRIORITY
#define SEGGER_RTT_MAX_INTERRUPT_PRIORITY   (0x20U)
#endif
#if !defined(SEGGER_RTT_LOCK) && !defined(SEGGER_RTT_UNLOCK)
#define SEGGER_RTT_LOCK()                                                                          \
    {                                                                                              \
        unsigned int keel_rtt_basepri;                                                             \
        __asm volatile("mrs %0, basepri\n\t"                                                       \
                       "msr basepri_max, %1\n\t"                                                   \
                       : "=&r"(keel_rtt_basepri)                                                   \
                       : "r"((unsigned int)(SEGGER_RTT_MAX_INTERRUPT_PRIORITY))                    \
                       : "memory");
#define SEGGER_RTT_UNLOCK()                                                                        \
        __asm volatile("msr basepri, %0\n\t" : : "r"(keel_rtt_basepri) : "memory");                \
    }
#endif
#endif
/* clang-format on */

#endif /* BSP_MCU_COMMON_SEGGER_RTT_CONF_H */
