#ifndef BSP_KEEL_BSP_H
#define BSP_KEEL_BSP_H

#include "core/err.h"
#include "core/reset.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define KEEL_BSP_FAULT_AUX_COUNT 4u

typedef enum
{
    KEEL_BSP_FAULT_NONE = 0,
    KEEL_BSP_FAULT_EXCEPTION = 1,
    KEEL_BSP_FAULT_NMI = 2,
    KEEL_BSP_FAULT_FATAL = 3,
} keel_bsp_fault_type_t;

/**
 * @brief ISA-neutral crash blackbox record restored from `.ram_fault`.
 *
 * `pc`/`ra`/`sp`/`status` keep their architectural meaning per ISA; `sp` is the active
 * stack/frame pointer. NMI and HardFault decode their stacked frame when it lies inside
 * usable SRAM (otherwise pc/ra/status stay zero). `line` carries the assertion line
 * (0 for exceptions and `keel_bsp_fatal`). `aux` is reserved for ISA-specific status
 * registers and is zero on ARMv6-M ports.
 */
typedef struct
{
    keel_bsp_fault_type_t type;
    uint32_t line;
    uint32_t pc;
    uint32_t ra;
    uint32_t sp;
    uint32_t status;
    uint32_t aux[KEEL_BSP_FAULT_AUX_COUNT];
    keel_err_t err;
} keel_bsp_fault_info_t;

/** @brief Initialize the board clock tree and (on baremetal) the SysTick timebase. */
KEEL_NODISCARD keel_err_t keel_bsp_clock_init(void);

/** @brief Return the active CPU core clock frequency in Hz. */
uint32_t keel_bsp_cpu_clock_hz(void);

/** @brief Return a human-readable description of the active system clock source. */
const char *keel_bsp_clock_desc(void);

/** @brief Initialize the diagnostic channel and bind the core log sink when compiled in. */
KEEL_NODISCARD keel_err_t keel_bsp_diag_init(void);

/** @brief Return the latched KEEL_RESET_* bitmask for the last reset. */
uint32_t keel_bsp_reset_cause_bits(void);

/** @brief Return a human-readable description of the last reset reason. */
const char *keel_bsp_reset_reason(void);

/**
 * @brief Inspect the saved fault record without clearing it.
 * @param out_info Optional destination; may be NULL to probe for a valid record.
 * @return true if a valid fault record is present.
 */
bool keel_bsp_peek_fault(keel_bsp_fault_info_t *out_info);

/**
 * @brief Retrieve and clear the saved fault record from the previous boot, if any.
 * @param out_info Optional destination; may be NULL to only consume the record.
 * @return true if a valid fault record was present.
 */
bool keel_bsp_last_fault(keel_bsp_fault_info_t *out_info);

/** @brief Enable the hardware watchdog; timeout_ms == 0 leaves it disabled. */
KEEL_NODISCARD keel_err_t keel_bsp_watchdog_init(uint32_t timeout_ms);

/** @brief Reload the hardware watchdog timer if enabled. */
void keel_bsp_watchdog_kick(void);

/** @brief Emit diagnostic bytes without tick ISRs or locks (bounded register poll). */
void keel_bsp_emergency_write(const char *data, size_t len);

/**
 * @brief Weak board hook invoked before fault persistence and reset.
 * @note  Override on safety-critical boards to disable actuators immediately.
 */
void keel_bsp_fault_emergency_hook(void);

/** @brief Handle an unrecoverable error: mask IRQs, run hook, persist record, reset. */
KEEL_NORETURN void keel_bsp_fatal(keel_err_t err);

#ifdef __cplusplus
}
#endif

#endif /* BSP_KEEL_BSP_H */
