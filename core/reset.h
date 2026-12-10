#ifndef CORE_RESET_H
#define CORE_RESET_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* Normalized hardware reset / wakeup causes (shared by single- and multi-firmware builds) */
#define KEEL_RESET_NONE 0u
#define KEEL_RESET_POR (1u << 0u)
#define KEEL_RESET_PIN (1u << 1u)
#define KEEL_RESET_SW (1u << 2u)
#define KEEL_RESET_WDT (1u << 3u)
#define KEEL_RESET_WWDT (1u << 4u)
#define KEEL_RESET_LOW_PWR (1u << 5u)
#define KEEL_RESET_STANDBY (1u << 6u)

/**
 * @brief Map a normalized KEEL_RESET_* bitmask to a concise static string.
 * @param cause    Normalized reset cause flags.
 * @param fallback Returned when no known bit is set (defaults to "UNKNOWN" if NULL).
 */
const char *keel_reset_cause_str(uint32_t cause, const char *fallback);

#ifdef __cplusplus
}
#endif

#endif /* CORE_RESET_H */
