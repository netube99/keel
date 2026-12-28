#ifndef CORE_RESET_H
#define CORE_RESET_H
#include "core/types.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
/* Normalized reset causes; priority: STANDBY > WDT > WWDT > SW > BOR > POR > NRST > LOW_PWR */
#define KEEL_RESET_NONE 0u
#define KEEL_RESET_BOR (1u << 0u)
#define KEEL_RESET_POR (1u << 1u)
#define KEEL_RESET_PIN (1u << 2u)
#define KEEL_RESET_SW (1u << 3u)
#define KEEL_RESET_WDT (1u << 4u)
#define KEEL_RESET_WWDT (1u << 5u)
#define KEEL_RESET_LOW_PWR (1u << 6u)
#define KEEL_RESET_STANDBY (1u << 7u)
const char *keel_reset_cause_str(uint32_t cause, const char *fallback);
#ifdef __cplusplus
}
#endif
#endif /* CORE_RESET_H */
