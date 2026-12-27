#include "core/ringbuf.h"
#include "core/assert.h"
#include <stdbool.h>
#include <string.h>
static bool is_power_of_two(size_t val)
{
    return (val >= 2u) && ((val & (val - 1u)) == 0u);
}
/* Shared index arithmetic: used/available bytes and contiguous wrap chunk. */
static inline size_t rb_used(size_t head, size_t tail)
{
    return (size_t)(head - tail);
}
static inline size_t rb_chunk(size_t idx, size_t cap, size_t len)
{
    size_t first = cap - idx;
    return (first < len) ? first : len;
}
keel_err_t keel_ringbuf_init(keel_ringbuf_t *rb, uint8_t *buf, size_t size)
{
    if ((rb == NULL) || (buf == NULL) || !is_power_of_two(size))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    rb->buf = buf;
    rb->mask = size - 1u;
    rb->head = 0u;
    rb->tail = 0u;
    return KEEL_OK;
}
void keel_ringbuf_clear(keel_ringbuf_t *rb)
{
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL));
    KEEL_ATOMIC_STORE_REL(&rb->head, 0u);
    KEEL_ATOMIC_STORE_REL(&rb->tail, 0u);
}
size_t keel_ringbuf_avail(const keel_ringbuf_t *rb)
{
    size_t tail = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL));
    tail = KEEL_ATOMIC_LOAD_RELAXED(&rb->tail);
    return rb_used(KEEL_ATOMIC_LOAD_ACQ(&rb->head), tail);
}
size_t keel_ringbuf_free(const keel_ringbuf_t *rb)
{
    size_t head = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL));
    head = KEEL_ATOMIC_LOAD_RELAXED(&rb->head);
    return (rb->mask + 1u) - rb_used(head, KEEL_ATOMIC_LOAD_ACQ(&rb->tail));
}
keel_err_t keel_ringbuf_push(keel_ringbuf_t *rb, uint8_t byte)
{
    size_t head = 0u;
    size_t used = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL));
    head = KEEL_ATOMIC_LOAD_RELAXED(&rb->head);
    used = rb_used(head, KEEL_ATOMIC_LOAD_ACQ(&rb->tail));
    if (used > rb->mask)
    {
        return KEEL_ERR_FULL;
    }
    rb->buf[head & rb->mask] = byte;
    KEEL_ATOMIC_STORE_REL(&rb->head, head + 1u);
    return KEEL_OK;
}
keel_err_t keel_ringbuf_pop(keel_ringbuf_t *rb, uint8_t *out_byte)
{
    size_t tail = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL) && (out_byte != NULL));
    tail = KEEL_ATOMIC_LOAD_RELAXED(&rb->tail);
    if (KEEL_ATOMIC_LOAD_ACQ(&rb->head) == tail)
    {
        return KEEL_ERR_EMPTY;
    }
    *out_byte = rb->buf[tail & rb->mask];
    KEEL_ATOMIC_STORE_REL(&rb->tail, tail + 1u);
    return KEEL_OK;
}
size_t keel_ringbuf_write_span(keel_ringbuf_t *rb, uint8_t **out_ptr)
{
    size_t head = 0u;
    size_t cap = 0u;
    size_t free_bytes = 0u;
    size_t idx = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL) && (out_ptr != NULL));
    cap = rb->mask + 1u;
    head = KEEL_ATOMIC_LOAD_RELAXED(&rb->head);
    free_bytes = cap - rb_used(head, KEEL_ATOMIC_LOAD_ACQ(&rb->tail));
    idx = head & rb->mask;
    *out_ptr = (free_bytes == 0u) ? NULL : &rb->buf[idx];
    return rb_chunk(idx, cap, free_bytes);
}
void keel_ringbuf_write_commit(keel_ringbuf_t *rb, size_t len)
{
    size_t head = 0u;
    size_t free_bytes = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL));
    if (len == 0u)
    {
        return;
    }
    head = KEEL_ATOMIC_LOAD_RELAXED(&rb->head);
    free_bytes = (rb->mask + 1u) - rb_used(head, KEEL_ATOMIC_LOAD_ACQ(&rb->tail));
    KEEL_ASSERT((len <= free_bytes) &&
                (len <= rb_chunk(head & rb->mask, rb->mask + 1u, free_bytes)));
    KEEL_ATOMIC_STORE_REL(&rb->head, head + len);
}
size_t keel_ringbuf_read_span(const keel_ringbuf_t *rb, const uint8_t **out_ptr)
{
    size_t tail = 0u;
    size_t cap = 0u;
    size_t avail = 0u;
    size_t idx = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL) && (out_ptr != NULL));
    cap = rb->mask + 1u;
    tail = KEEL_ATOMIC_LOAD_RELAXED(&rb->tail);
    avail = rb_used(KEEL_ATOMIC_LOAD_ACQ(&rb->head), tail);
    idx = tail & rb->mask;
    *out_ptr = (avail == 0u) ? NULL : &rb->buf[idx];
    return rb_chunk(idx, cap, avail);
}
void keel_ringbuf_read_consume(keel_ringbuf_t *rb, size_t len)
{
    size_t tail = 0u;
    size_t avail = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL));
    if (len == 0u)
    {
        return;
    }
    tail = KEEL_ATOMIC_LOAD_RELAXED(&rb->tail);
    avail = rb_used(KEEL_ATOMIC_LOAD_ACQ(&rb->head), tail);
    KEEL_ASSERT((len <= avail) && (len <= rb_chunk(tail & rb->mask, rb->mask + 1u, avail)));
    KEEL_ATOMIC_STORE_REL(&rb->tail, tail + len);
}
size_t keel_ringbuf_write(keel_ringbuf_t *rb, const uint8_t *data, size_t len)
{
    size_t cap = 0u;
    size_t head = 0u;
    size_t to_write = 0u;
    size_t idx = 0u;
    size_t first = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL) && (data != NULL));
    cap = rb->mask + 1u;
    head = KEEL_ATOMIC_LOAD_RELAXED(&rb->head);
    to_write = cap - rb_used(head, KEEL_ATOMIC_LOAD_ACQ(&rb->tail));
    if (to_write > len)
    {
        to_write = len;
    }
    if (to_write == 0u)
    {
        return 0u;
    }
    idx = head & rb->mask;
    first = rb_chunk(idx, cap, to_write);
    (void)memcpy(&rb->buf[idx], data, first);
    if (to_write > first)
    {
        (void)memcpy(&rb->buf[0], &data[first], to_write - first);
    }
    KEEL_ATOMIC_STORE_REL(&rb->head, head + to_write);
    return to_write;
}
size_t keel_ringbuf_read(keel_ringbuf_t *rb, uint8_t *out_data, size_t len)
{
    size_t cap = 0u;
    size_t tail = 0u;
    size_t to_read = 0u;
    size_t idx = 0u;
    size_t first = 0u;
    KEEL_ASSERT((rb != NULL) && (rb->buf != NULL) && (out_data != NULL));
    cap = rb->mask + 1u;
    tail = KEEL_ATOMIC_LOAD_RELAXED(&rb->tail);
    to_read = rb_used(KEEL_ATOMIC_LOAD_ACQ(&rb->head), tail);
    if (to_read > len)
    {
        to_read = len;
    }
    if (to_read == 0u)
    {
        return 0u;
    }
    idx = tail & rb->mask;
    first = rb_chunk(idx, cap, to_read);
    (void)memcpy(out_data, &rb->buf[idx], first);
    if (to_read > first)
    {
        (void)memcpy(&out_data[first], &rb->buf[0], to_read - first);
    }
    KEEL_ATOMIC_STORE_REL(&rb->tail, tail + to_read);
    return to_read;
}
