#include "core/ringbuf.h"

#include <stdatomic.h>
#include <stddef.h>

static bool is_power_of_two(size_t val)
{
    return (val >= 2u) && ((val & (val - 1u)) == 0u);
}

keel_err_t ringbuf_init(ringbuf_t *rb, uint8_t *buf, size_t size)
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

void ringbuf_clear(ringbuf_t *rb)
{
    if (rb != NULL)
    {
        rb->head = 0u;
        rb->tail = 0u;
    }
}

size_t ringbuf_avail(const ringbuf_t *rb)
{
    if ((rb == NULL) || (rb->buf == NULL))
    {
        return 0u;
    }

    return (size_t)(rb->head - rb->tail);
}

size_t ringbuf_free(const ringbuf_t *rb)
{
    if ((rb == NULL) || (rb->buf == NULL))
    {
        return 0u;
    }

    return (rb->mask + 1u) - ringbuf_avail(rb);
}

keel_err_t ringbuf_push(ringbuf_t *rb, uint8_t byte)
{
    size_t head = 0u;
    size_t tail = 0u;

    if ((rb == NULL) || (rb->buf == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    head = rb->head;
    tail = rb->tail;
    if ((size_t)(head - tail) > rb->mask)
    {
        return KEEL_ERR_NO_MEM;
    }

    rb->buf[head & rb->mask] = byte;
    atomic_signal_fence(memory_order_release);
    rb->head = head + 1u;
    return KEEL_OK;
}

keel_err_t ringbuf_pop(ringbuf_t *rb, uint8_t *out_byte)
{
    size_t head = 0u;
    size_t tail = 0u;

    if ((rb == NULL) || (rb->buf == NULL) || (out_byte == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    head = rb->head;
    tail = rb->tail;
    if (head == tail)
    {
        return KEEL_ERR_BUSY;
    }

    atomic_signal_fence(memory_order_acquire);
    *out_byte = rb->buf[tail & rb->mask];
    atomic_signal_fence(memory_order_release);
    rb->tail = tail + 1u;
    return KEEL_OK;
}

size_t ringbuf_write(ringbuf_t *rb, const uint8_t *data, size_t len)
{
    size_t written = 0u;

    if ((rb == NULL) || (rb->buf == NULL) || (data == NULL))
    {
        return 0u;
    }

    while (written < len)
    {
        if (ringbuf_push(rb, data[written]) != KEEL_OK)
        {
            break;
        }
        written++;
    }
    return written;
}

size_t ringbuf_read(ringbuf_t *rb, uint8_t *out_data, size_t len)
{
    size_t count = 0u;

    if ((rb == NULL) || (rb->buf == NULL) || (out_data == NULL))
    {
        return 0u;
    }

    while (count < len)
    {
        if (ringbuf_pop(rb, &out_data[count]) != KEEL_OK)
        {
            break;
        }
        count++;
    }
    return count;
}
