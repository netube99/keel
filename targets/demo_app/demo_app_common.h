#ifndef TARGETS_DEMO_APP_COMMON_H
#define TARGETS_DEMO_APP_COMMON_H

#include "core/err.h"
#include "core/types.h"

#define DEMO_APP_TAG "demo_app"

/**
 * @brief Recommended 3-stage startup orchestration built from atomic keel_bsp_* primitives:
 *        Stage 1 (clock + watchdog) -> Stage 2 (diag + reset/fault report) -> Stage 3 (devices).
 * @return KEEL_OK on success, or the first non-OK error code.
 */
KEEL_NODISCARD keel_err_t demo_app_startup_stages_1_to_3(void);

#endif /* TARGETS_DEMO_APP_COMMON_H */
