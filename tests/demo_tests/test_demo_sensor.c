#include "drivers/demo_sensor.h"
#include "tests/keel/test_harness.h"

#include <stdio.h>

typedef struct
{
    uint32_t busy_left;
    keel_err_t result;
    int32_t raw;
    uint32_t calls;
} fake_sensor_ctx_t;

static keel_err_t fake_read_raw(void *ctx, int32_t *out_raw)
{
    fake_sensor_ctx_t *fake = (fake_sensor_ctx_t *)ctx;

    fake->calls++;
    if (fake->busy_left > 0u)
    {
        fake->busy_left--;
        return KEEL_ERR_BUSY;
    }
    if (fake->result == KEEL_OK)
    {
        *out_raw = fake->raw;
    }
    return fake->result;
}

int main(void)
{
    fake_sensor_ctx_t fake = {.busy_left = 0u, .result = KEEL_OK, .raw = 2530, .calls = 0u};
    const demo_sensor_ops_t ops = {.read_raw = fake_read_raw};
    demo_sensor_t dev;
    int32_t val = 0;

    TEST_ASSERT(demo_sensor_init(NULL, &ops, &fake, 2u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(demo_sensor_init(&dev, NULL, &fake, 2u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(demo_sensor_init(&dev, &ops, &fake, 2u) == KEEL_OK);

    /* Nominal read */
    TEST_ASSERT(demo_sensor_read_centi_c(&dev, &val) == KEEL_OK);
    TEST_ASSERT((val == 2530) && (fake.calls == 1u));

    /* Retry on KEEL_ERR_BUSY succeeds within budget */
    fake.busy_left = 2u;
    fake.calls = 0u;
    TEST_ASSERT(demo_sensor_read_centi_c(&dev, &val) == KEEL_OK);
    TEST_ASSERT(fake.calls == 3u);

    /* Exhausted retries return KEEL_ERR_TIMEOUT */
    fake.busy_left = 3u;
    fake.calls = 0u;
    TEST_ASSERT(demo_sensor_read_centi_c(&dev, &val) == KEEL_ERR_TIMEOUT);
    TEST_ASSERT(fake.calls == 3u);

    /* Out-of-range raw reading rejected */
    fake.busy_left = 0u;
    fake.raw = DEMO_SENSOR_MAX_RAW + 1;
    TEST_ASSERT(demo_sensor_read_centi_c(&dev, &val) == KEEL_ERR_FAIL);

    /* Bus failure propagates immediately */
    fake.result = KEEL_ERR_IO;
    TEST_ASSERT(demo_sensor_read_centi_c(&dev, &val) == KEEL_ERR_IO);

    (void)printf("All demo_sensor host tests passed.\n");
    return 0;
}
