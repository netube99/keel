#ifndef CORE_ASSERT_H
#define CORE_ASSERT_H

#include <stdint.h>
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Callback invoked when @ref KEEL_ASSERT fails.
 */
typedef void (*keel_assert_handler_t)(const char *file, uint32_t line, const char *expr);

/**
 * @brief Register a custom handler for assertion failures (e.g. keel_bsp_fatal).
 */
void keel_assert_set_handler(keel_assert_handler_t handler);

/**
 * @brief Internal assertion failure entry point (do not call directly).
 */
KEEL_NORETURN void keel_assert_fail(const char *file, uint32_t line, const char *expr);

#define KEEL_ASSERT(cond)                                          \
    do                                                             \
    {                                                              \
        if (!(cond))                                               \
        {                                                          \
            keel_assert_fail(__FILE__, (uint32_t)__LINE__, #cond); \
        }                                                          \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif /* CORE_ASSERT_H */
