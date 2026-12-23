#include "middleware/demo_telemetry.h"

#include "core/crc.h"

#include <string.h>

#define DEMO_TELEM_MAGIC0 ((uint8_t)'K')
#define DEMO_TELEM_MAGIC1 ((uint8_t)'T')
#define DEMO_TELEM_PAYLOAD_LEN 12u

static void put_le16(uint8_t *dst, uint16_t val)
{
    uint32_t u = (uint32_t)val;

    dst[0] = (uint8_t)(u & 0xFFu);
    dst[1] = (uint8_t)((u >> 8u) & 0xFFu);
}

static void put_le32(uint8_t *dst, uint32_t val)
{
    dst[0] = (uint8_t)(val & 0xFFu);
    dst[1] = (uint8_t)((val >> 8u) & 0xFFu);
    dst[2] = (uint8_t)((val >> 16u) & 0xFFu);
    dst[3] = (uint8_t)((val >> 24u) & 0xFFu);
}

static uint16_t get_le16(const uint8_t *src)
{
    return (uint16_t)((uint32_t)src[0] | ((uint32_t)src[1] << 8u));
}

static uint32_t get_le32(const uint8_t *src)
{
    return (uint32_t)src[0] | ((uint32_t)src[1] << 8u) | ((uint32_t)src[2] << 16u) |
           ((uint32_t)src[3] << 24u);
}

static bool telem_lock(demo_telemetry_t *telem)
{
    if (telem->lock_fn == NULL)
    {
        return true;
    }
    return telem->lock_fn(telem->lock_ctx);
}

static void telem_unlock(demo_telemetry_t *telem)
{
    if (telem->unlock_fn != NULL)
    {
        telem->unlock_fn(telem->lock_ctx);
    }
}

static void encode_frame(const demo_telemetry_snapshot_t *snap, uint8_t *out_frame)
{
    uint32_t crc = KEEL_CRC32_INIT;

    out_frame[0] = DEMO_TELEM_MAGIC0;
    out_frame[1] = DEMO_TELEM_MAGIC1;
    out_frame[2] = snap->flags;
    out_frame[3] = (uint8_t)(snap->sample_count & 0xFFu);
    put_le16(&out_frame[4], (uint16_t)snap->last_temp_deci_c);
    put_le16(&out_frame[6], snap->last_vdd_mv);
    put_le16(&out_frame[8], (uint16_t)snap->extra_metric);
    put_le16(&out_frame[10], (uint16_t)(snap->sample_count >> 8u));

    /* Streaming keel_crc32_update() across header + payload demonstrates incremental CRC. */
    crc = keel_crc32_update(crc, &out_frame[0], 4u);
    crc = keel_crc32_update(crc, &out_frame[4], DEMO_TELEM_PAYLOAD_LEN - 4u);
    put_le32(&out_frame[DEMO_TELEM_PAYLOAD_LEN], ~crc);
}

void demo_telemetry_init(demo_telemetry_t *telem, uint8_t base_flags)
{
    if (telem == NULL)
    {
        return;
    }
    (void)memset(telem, 0, sizeof(*telem));
    telem->state.flags = base_flags;
}

void demo_telemetry_set_lock(demo_telemetry_t *telem, demo_telemetry_lock_fn_t lock_fn,
                             demo_telemetry_unlock_fn_t unlock_fn, void *ctx)
{
    if (telem == NULL)
    {
        return;
    }
    telem->lock_fn = lock_fn;
    telem->unlock_fn = unlock_fn;
    telem->lock_ctx = ctx;
}

keel_err_t demo_telemetry_record(demo_telemetry_t *telem, int16_t temp_deci_c, uint16_t vdd_mv,
                                 int16_t extra_metric, uint8_t set_flags)
{
    if (telem == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (!telem_lock(telem))
    {
        return KEEL_ERR_TIMEOUT;
    }

    if (telem->state.sample_count == 0u)
    {
        telem->state.min_temp_deci_c = temp_deci_c;
        telem->state.max_temp_deci_c = temp_deci_c;
    }
    else
    {
        if (temp_deci_c < telem->state.min_temp_deci_c)
        {
            telem->state.min_temp_deci_c = temp_deci_c;
        }
        if (temp_deci_c > telem->state.max_temp_deci_c)
        {
            telem->state.max_temp_deci_c = temp_deci_c;
        }
    }

    telem->state.sample_count++;
    telem->state.last_temp_deci_c = temp_deci_c;
    telem->state.last_vdd_mv = vdd_mv;
    telem->state.extra_metric = extra_metric;
    telem->state.flags = (uint8_t)(telem->state.flags | set_flags);

    telem_unlock(telem);
    return KEEL_OK;
}

keel_err_t demo_telemetry_snapshot(demo_telemetry_t *telem, demo_telemetry_snapshot_t *out_snap,
                                   uint8_t *out_frame, size_t frame_cap)
{
    demo_telemetry_snapshot_t snap;

    if ((telem == NULL) || ((out_frame != NULL) && (frame_cap < DEMO_TELEM_FRAME_SIZE)))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (!telem_lock(telem))
    {
        return KEEL_ERR_TIMEOUT;
    }

    snap = telem->state;
    telem_unlock(telem);

    if (out_snap != NULL)
    {
        *out_snap = snap;
    }
    if (out_frame != NULL)
    {
        encode_frame(&snap, out_frame);
    }
    return KEEL_OK;
}

keel_err_t demo_telemetry_decode_frame(const uint8_t *frame, size_t len,
                                       demo_telemetry_snapshot_t *out_snap)
{
    uint32_t expected_crc = 0u;
    uint32_t actual_crc = 0u;

    if ((frame == NULL) || (out_snap == NULL) || (len < DEMO_TELEM_FRAME_SIZE))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if ((frame[0] != DEMO_TELEM_MAGIC0) || (frame[1] != DEMO_TELEM_MAGIC1))
    {
        return KEEL_ERR_CRC;
    }

    expected_crc = get_le32(&frame[DEMO_TELEM_PAYLOAD_LEN]);
    actual_crc = keel_crc32(frame, DEMO_TELEM_PAYLOAD_LEN);
    if (expected_crc != actual_crc)
    {
        return KEEL_ERR_CRC;
    }

    (void)memset(out_snap, 0, sizeof(*out_snap));
    out_snap->flags = frame[2];
    out_snap->sample_count = (uint32_t)frame[3] | ((uint32_t)get_le16(&frame[10]) << 8u);
    out_snap->last_temp_deci_c = (int16_t)get_le16(&frame[4]);
    out_snap->last_vdd_mv = get_le16(&frame[6]);
    out_snap->extra_metric = (int16_t)get_le16(&frame[8]);
    return KEEL_OK;
}
