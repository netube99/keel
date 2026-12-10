#ifndef CORE_TYPES_H
#define CORE_TYPES_H

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__cplusplus)
#define KEEL_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#else
#define KEEL_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
#endif

KEEL_STATIC_ASSERT(CHAR_BIT == 8, "keel requires 8-bit char targets (CHAR_BIT == 8)");

#ifndef KEEL_ARRAY_SIZE
#define KEEL_ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))
#endif

#ifndef KEEL_UNUSED
#define KEEL_UNUSED(x) ((void)(x))
#endif

/**
 * @brief Explicitly discard a KEEL_NODISCARD return value on best-effort paths.
 */
#ifndef KEEL_IGNORE_RESULT
#define KEEL_IGNORE_RESULT(expr) \
    do                           \
    {                            \
        if (expr)                \
        {                        \
        }                        \
    } while (0)
#endif

#if defined(__GNUC__) || defined(__clang__) || defined(__ARMCC_VERSION)
#define KEEL_USED __attribute__((used))
#define KEEL_WEAK __attribute__((weak))
#define KEEL_SECTION(sec) __attribute__((section(sec)))
#define KEEL_NODISCARD __attribute__((warn_unused_result))
#define KEEL_ALIGNED(n) __attribute__((aligned(n)))
#elif defined(__ICCARM__)
#define KEEL_USED __root
#define KEEL_WEAK __weak
#define KEEL_SECTION(sec) __attribute__((section(sec)))
#define KEEL_NODISCARD
#define KEEL_ALIGNED(n) __attribute__((aligned(n)))
#else
#error "Unsupported compiler: define KEEL_USED/KEEL_WEAK/KEEL_SECTION/KEEL_ALIGNED in core/types.h"
#endif

#if defined(__cplusplus)
#define KEEL_NORETURN [[noreturn]]
#else
#define KEEL_NORETURN _Noreturn
#endif

#endif /* CORE_TYPES_H */
