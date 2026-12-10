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

typedef struct
{
    keel_bsp_fault_type_t type;
    uint16_t owner_fw_id;
    uint32_t pc;
    uint32_t ra;
    uint32_t sp;
    uint32_t status;
    uint32_t aux[KEEL_BSP_FAULT_AUX_COUNT];
    const char *aux_desc;
    keel_err_t err;
} keel_bsp_fault_info_t;

/**
 * @brief Initialize the board's default system clock tree and monotonic timebase.
 * @note  Atomic primitive; low-power or bootloader targets may skip this or select
 *        a custom board/MCU clock profile instead.
 */
KEEL_NODISCARD keel_err_t keel_bsp_clock_init(void);

/**
 * @brief Return the active CPU core clock frequency in Hz.
 * @note  Implemented by each MCU clock module (e.g., bsp/mcu/<mcu>/clock.c).
 */
uint32_t keel_bsp_cpu_clock_hz(void);

/**
 * @brief Return a human-readable description of the active system clock source.
 */
const char *keel_bsp_clock_desc(void);

/**
 * @brief Initialize the diagnostic communication channel and bind core/log sink.
 * @note  Provided by optional board module 'diag'.
 */
KEEL_NODISCARD keel_err_t keel_bsp_diag_init(void);

/**
 * @brief Return a human-readable description of the last reset reason.
 */
const char *keel_bsp_reset_reason(void);

/**
 * @brief Inspect the saved fault record without clearing it (used by Bootloader).
 * @return true if a valid fault record is present.
 */
bool keel_bsp_peek_fault(keel_bsp_fault_info_t *out_info);

/**
 * @brief Retrieve and clear the saved fault record from the previous boot, if any.
 * @return true if a valid fault record was present.
 */
bool keel_bsp_last_fault(keel_bsp_fault_info_t *out_info);

/**
 * @brief Explicitly enable or reconfigure the hardware watchdog timer.
 * @param timeout_ms Desired timeout in milliseconds (0 = leave disabled).
 */
KEEL_NODISCARD keel_err_t keel_bsp_watchdog_init(uint32_t timeout_ms);

/**
 * @brief Reload the hardware watchdog timer if enabled.
 */
void keel_bsp_watchdog_kick(void);

/**
 * @brief Emit emergency diagnostic bytes without relying on tick ISRs or locks.
 * @note  Safe to call from masked-IRQ assert/fatal paths (bounded register poll).
 */
void keel_bsp_emergency_write(const char *data, size_t len);

/**
 * @brief Optional board-level emergency hook invoked before fault persistence and reset.
 * @note  Default weak implementation is a no-op. Safety-critical boards (e.g., motor
 *        drives, power stages) should override this to immediately disable outputs.
 */
void keel_bsp_fault_emergency_hook(void);

/**
 * @brief Handle an unrecoverable firmware error without returning.
 * @param err Error code that triggered the fatal halt.
 */
KEEL_NORETURN void keel_bsp_fatal(keel_err_t err);

#ifdef __cplusplus
}
#endif

#endif /* BSP_KEEL_BSP_H */
