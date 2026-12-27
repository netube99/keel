#ifndef CORE_ASSERT_H
#define CORE_ASSERT_H
#include <stdint.h>
#include "core/types.h"
#ifdef __cplusplus
extern "C"
{
#endif
/* Link-time contract implemented by BSP (host tests provide longjmp interception). */
KEEL_NORETURN void keel_assert_fail(const char *file, uint32_t line);
/* KEEL_ASSERT_TERSE=1 drops file strings (NULL + line only) for size-constrained targets. */
#if defined(KEEL_ASSERT_TERSE) && (KEEL_ASSERT_TERSE != 0)
#define KEEL_ASSERT(cond)                               \
    do                                                  \
    {                                                   \
        if (!(cond))                                    \
        {                                               \
            keel_assert_fail(NULL, (uint32_t)__LINE__); \
        }                                               \
    } while (0)
#else
#define KEEL_ASSERT(cond)                                   \
    do                                                      \
    {                                                       \
        if (!(cond))                                        \
        {                                                   \
            keel_assert_fail(__FILE__, (uint32_t)__LINE__); \
        }                                                   \
    } while (0)
#endif
#ifdef __cplusplus
}
#endif
#endif /* CORE_ASSERT_H */
