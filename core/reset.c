#include "core/reset.h"
#include <stddef.h>
const char *keel_reset_cause_str(uint32_t cause, const char *fallback)
{
    if ((cause & KEEL_RESET_STANDBY) != 0u)
    {
        return "STANDBY";
    }
    if ((cause & KEEL_RESET_WDT) != 0u)
    {
        return "WDT";
    }
    if ((cause & KEEL_RESET_WWDT) != 0u)
    {
        return "WWDT";
    }
    if ((cause & KEEL_RESET_SW) != 0u)
    {
        return "SW";
    }
    if ((cause & KEEL_RESET_BOR) != 0u)
    {
        return "BOR";
    }
    if ((cause & KEEL_RESET_POR) != 0u)
    {
        return "POR";
    }
    if ((cause & KEEL_RESET_PIN) != 0u)
    {
        return "NRST";
    }
    if ((cause & KEEL_RESET_LOW_PWR) != 0u)
    {
        return "LOW_PWR";
    }
    return (fallback != NULL) ? fallback : "UNKNOWN";
}
