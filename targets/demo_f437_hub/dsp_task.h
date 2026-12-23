#ifndef TARGETS_DEMO_F437_HUB_DSP_TASK_H
#define TARGETS_DEMO_F437_HUB_DSP_TASK_H

#include "core/err.h"
#include "core/types.h"
#include "middleware/rtos/demo_hub_svc.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Start the FPU DSP task + TMR6/ADC1/DMA1 zero-copy ringbuf pipeline.
 *        Demonstrates multi-file targets (KEEL_TARGET_SRCS) and KEEL_TARGET_LIBS "m".
 */
KEEL_NODISCARD keel_err_t hub_dsp_start(demo_hub_svc_t *hub);

#ifdef __cplusplus
}
#endif

#endif /* TARGETS_DEMO_F437_HUB_DSP_TASK_H */
