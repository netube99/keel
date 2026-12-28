#ifndef DRIVERS_DEMO_SENSOR_H
#define DRIVERS_DEMO_SENSOR_H

#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define DEMO_SENSOR_MIN_RAW (-4000) /* -40.00 C */
#define DEMO_SENSOR_MAX_RAW 12500   /* 125.00 C */

typedef struct
{
    keel_err_t (*read_raw)(void *ctx, int32_t *out_raw);
} demo_sensor_ops_t;

typedef struct
{
    const demo_sensor_ops_t *ops;
    void *ctx;
    uint32_t max_retries;
} demo_sensor_t;

KEEL_NODISCARD keel_err_t demo_sensor_init(demo_sensor_t *dev, const demo_sensor_ops_t *ops,
                                           void *ctx, uint32_t max_retries);

/** @brief Read temperature in centi-degrees Celsius (0.01 C), retrying on KEEL_ERR_BUSY. */
KEEL_NODISCARD keel_err_t demo_sensor_read_centi_c(const demo_sensor_t *dev, int32_t *out_centi_c);

#ifdef __cplusplus
}
#endif

#endif /* DRIVERS_DEMO_SENSOR_H */
