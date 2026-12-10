#include "bsp/keel_bsp.h"
#include "core/log.h"
#include "core/osal.h"
#include "core/types.h"

#include <stdio.h>

static void host_log_stdout_sink(const char *data, size_t len, const void *ctx)
{
    KEEL_UNUSED(ctx);
    if ((data != NULL) && (len > 0u))
    {
        (void)fwrite(data, 1u, len, stdout);
        (void)fflush(stdout);
    }
}

keel_err_t keel_bsp_diag_init(void)
{
    keel_log_init(host_log_stdout_sink, NULL, keel_osal_get_tick_ms);
    keel_log_set_level(KEEL_LOG_LEVEL_INFO);
    return KEEL_OK;
}
