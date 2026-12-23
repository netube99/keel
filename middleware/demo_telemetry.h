#ifndef MIDDLEWARE_DEMO_TELEMETRY_H
#define MIDDLEWARE_DEMO_TELEMETRY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Portable Zone A telemetry aggregator & binary CRC32 frame codec.
 *
 * Shared unchanged across baremetal (L021, lock_fn=NULL), FreeRTOS (F437, mutex lock),
 * and host unit tests. Demonstrates keel's OS-free Zone A reuse without an OSAL.
 */
#define DEMO_TELEM_FRAME_SIZE 16u
#define DEMO_TELEM_FLAG_DEEPSLEEP (1u << 0u)
#define DEMO_TELEM_FLAG_RTOS_HUB (1u << 1u)
#define DEMO_TELEM_FLAG_FAULT_SEEN (1u << 2u)

typedef bool (*demo_telemetry_lock_fn_t)(void *ctx);
typedef void (*demo_telemetry_unlock_fn_t)(void *ctx);

typedef struct
{
    uint32_t sample_count;
    int16_t last_temp_deci_c;
    int16_t min_temp_deci_c;
    int16_t max_temp_deci_c;
    uint16_t last_vdd_mv;
    int16_t extra_metric; /* Board-defined: e.g. sleep count (L021) or noise dB*10 (F437) */
    uint8_t flags;
} demo_telemetry_snapshot_t;

typedef struct
{
    demo_telemetry_snapshot_t state;
    demo_telemetry_lock_fn_t lock_fn;
    demo_telemetry_unlock_fn_t unlock_fn;
    void *lock_ctx;
} demo_telemetry_t;

void demo_telemetry_init(demo_telemetry_t *telem, uint8_t base_flags);

/** @brief Optional mutex hooks (leave NULL on baremetal). */
void demo_telemetry_set_lock(demo_telemetry_t *telem, demo_telemetry_lock_fn_t lock_fn,
                             demo_telemetry_unlock_fn_t unlock_fn, void *ctx);

/** @brief Record one sample and update min/max/count statistics. */
KEEL_NODISCARD keel_err_t demo_telemetry_record(demo_telemetry_t *telem, int16_t temp_deci_c,
                                                uint16_t vdd_mv, int16_t extra_metric,
                                                uint8_t set_flags);

/** @brief Read a coherent snapshot and optionally encode a 16 B CRC32 wire frame. */
KEEL_NODISCARD keel_err_t demo_telemetry_snapshot(demo_telemetry_t *telem,
                                                  demo_telemetry_snapshot_t *out_snap,
                                                  uint8_t *out_frame, size_t frame_cap);

/** @brief Decode and verify magic + IEEE CRC32 of a 16 B wire frame. */
KEEL_NODISCARD keel_err_t demo_telemetry_decode_frame(const uint8_t *frame, size_t len,
                                                      demo_telemetry_snapshot_t *out_snap);

#ifdef __cplusplus
}
#endif

#endif /* MIDDLEWARE_DEMO_TELEMETRY_H */
