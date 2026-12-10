#include "core/assert.h"
#include "core/types.h"

#include <stddef.h>

static keel_assert_handler_t g_assert_handler = NULL;

void keel_assert_set_handler(keel_assert_handler_t handler)
{
    g_assert_handler = handler;
}

KEEL_NORETURN void keel_assert_fail(const char *file, uint32_t line, const char *expr)
{
    if (g_assert_handler != NULL)
    {
        g_assert_handler(file, line, expr);
    }

    /* Fallback halt if no handler is registered or handler returns */
    for (;;)
    {
        KEEL_UNUSED(file);
        KEEL_UNUSED(line);
        KEEL_UNUSED(expr);
    }
}
