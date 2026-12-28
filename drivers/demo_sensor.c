#include "drivers/demo_sensor.h"

#include <stddef.h>

keel_err_t demo_sensor_init(demo_sensor_t *dev, const demo_sensor_ops_t *ops, void *ctx,
                            uint32_t max_retries)
{
    if ((dev == NULL) || (ops == NULL) || (ops->read_raw == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    dev->ops = ops;
    dev->ctx = ctx;
    dev->max_retries = max_retries;
    return KEEL_OK;
}

keel_err_t demo_sensor_read_centi_c(const demo_sensor_t *dev, int32_t *out_centi_c)
{
    if ((dev == NULL) || (dev->ops == NULL) || (dev->ops->read_raw == NULL) ||
        (out_centi_c == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    for (uint32_t attempt = 0u;; attempt++)
    {
        int32_t raw = 0;
        keel_err_t err = dev->ops->read_raw(dev->ctx, &raw);
        if (err == KEEL_ERR_BUSY)
        {
            if (attempt >= dev->max_retries)
            {
                return KEEL_ERR_TIMEOUT;
            }
            continue;
        }
        if (err != KEEL_OK)
        {
            return err;
        }
        if ((raw < DEMO_SENSOR_MIN_RAW) || (raw > DEMO_SENSOR_MAX_RAW))
        {
            return KEEL_ERR_FAIL;
        }
        *out_centi_c = raw;
        return KEEL_OK;
    }
}
