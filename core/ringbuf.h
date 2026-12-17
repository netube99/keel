#ifndef CORE_RINGBUF_H
#define CORE_RINGBUF_H
#include <stddef.h>
#include <stdint.h>
#include "core/err.h"
#include "core/types.h"
#ifdef __cplusplus
extern "C"
{
#endif
/*
 * Lock-free SPSC byte ring buffer. Capacity is a power of two (>= 2).
 * Indices are plain size_t (identical C17/C++17 layout); ringbuf.c uses load/store-only
 * atomics (relaxed own index + acquire peer index, release store to publish data), so
 * Cortex-M0+ links without libatomic. `avail()` is consumer-view, `free()` producer-view.
 * Unsigned index arithmetic wraps cleanly across SIZE_MAX.
 */
typedef struct
{
    uint8_t *buf;
    size_t mask;
    size_t head;
    size_t tail;
} keel_ringbuf_t;
KEEL_NODISCARD keel_err_t keel_ringbuf_init(keel_ringbuf_t *rb, uint8_t *buf, size_t size);
/* Reset indices to 0; only safe while quiescent (no active producer/consumer). */
void keel_ringbuf_clear(keel_ringbuf_t *rb);
size_t keel_ringbuf_avail(const keel_ringbuf_t *rb);
size_t keel_ringbuf_free(const keel_ringbuf_t *rb);
/* push/pop are intentionally not KEEL_NODISCARD: dropping bytes in ISR context is legal. */
keel_err_t keel_ringbuf_push(keel_ringbuf_t *rb, uint8_t byte);     /* KEEL_ERR_FULL when full */
keel_err_t keel_ringbuf_pop(keel_ringbuf_t *rb, uint8_t *out_byte); /* KEEL_ERR_EMPTY */
size_t keel_ringbuf_write(keel_ringbuf_t *rb, const uint8_t *data, size_t len);
size_t keel_ringbuf_read(keel_ringbuf_t *rb, uint8_t *out_data, size_t len);
/* Zero-copy DMA spans: contiguous writable/readable bytes; *_ptr is NULL when empty/full. */
size_t keel_ringbuf_write_span(keel_ringbuf_t *rb, uint8_t **out_ptr);
/* Commit/consume bytes only within the contiguous span just returned. */
void keel_ringbuf_write_commit(keel_ringbuf_t *rb, size_t len);
size_t keel_ringbuf_read_span(const keel_ringbuf_t *rb, const uint8_t **out_ptr);
void keel_ringbuf_read_consume(keel_ringbuf_t *rb, size_t len);
#ifdef __cplusplus
}
#endif
#endif /* CORE_RINGBUF_H */
