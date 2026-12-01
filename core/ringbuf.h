#ifndef CORE_RINGBUF_H
#define CORE_RINGBUF_H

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
 * @brief Lock-free single-producer / single-consumer (SPSC) byte ring buffer.
 * @note  Capacity must be a power of two (at least 2 bytes).
 */
typedef struct
{
    uint8_t *buf;
    size_t mask;
    volatile size_t head;
    volatile size_t tail;
} ringbuf_t;

/**
 * @brief Initialize a ring buffer over a caller-owned power-of-two array.
 */
CORE_NODISCARD keel_err_t ringbuf_init(ringbuf_t *rb, uint8_t *buf,
                                       size_t size);

/**
 * @brief Reset read and write indices to empty.
 * @note  Not ISR-safe while a producer or consumer ISR is active.
 */
void ringbuf_clear(ringbuf_t *rb);

/**
 * @brief Return the number of bytes currently available to read.
 */
size_t ringbuf_avail(const ringbuf_t *rb);

/**
 * @brief Return the number of free bytes available to write.
 */
size_t ringbuf_free(const ringbuf_t *rb);

/**
 * @brief Push a single byte into the ring buffer.
 * @return KEEL_OK on success, KEEL_ERR_NO_MEM if full, KEEL_ERR_INVALID_ARG on bad arg.
 */
CORE_NODISCARD keel_err_t ringbuf_push(ringbuf_t *rb, uint8_t byte);

/**
 * @brief Pop a single byte from the ring buffer.
 * @return KEEL_OK on success, KEEL_ERR_BUSY if empty, KEEL_ERR_INVALID_ARG on bad arg.
 */
CORE_NODISCARD keel_err_t ringbuf_pop(ringbuf_t *rb, uint8_t *out_byte);

/**
 * @brief Write up to @p len bytes into the ring buffer.
 * @return Number of bytes actually written.
 */
size_t ringbuf_write(ringbuf_t *rb, const uint8_t *data, size_t len);

/**
 * @brief Read up to @p len bytes from the ring buffer.
 * @return Number of bytes actually read.
 */
size_t ringbuf_read(ringbuf_t *rb, uint8_t *out_data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* CORE_RINGBUF_H */
