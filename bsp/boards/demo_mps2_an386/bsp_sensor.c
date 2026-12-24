#include "bsp/bsp_demo_sensor.h"

static uint32_t g_sim_step = 0u;

static keel_err_t board_sensor_read_raw(void *ctx, int32_t *out_raw)
{
    (void)ctx;
    if (out_raw == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    /* Deterministic synthetic reading (~25.0 C + 0.1 C/step) for QEMU verification. */
    *out_raw = 2500 + (int32_t)((g_sim_step % 10u) * 10u);
    g_sim_step++;
    return KEEL_OK;
}

const demo_sensor_ops_t *bsp_demo_sensor_ops(void)
{
    static const demo_sensor_ops_t k_ops = {
        .read_raw = board_sensor_read_raw,
        .ctx = NULL,
    };
    return &k_ops;
}
