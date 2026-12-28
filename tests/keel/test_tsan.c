#include "core/ringbuf.h"
#include "tests/keel/test_harness.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#define TSAN_TOTAL 200000u
static keel_ringbuf_t g_rb;
static uint8_t g_buf[64];
static void *tsan_producer(void *arg)
{
    size_t sent = 0u;
    uint8_t batch[17];
    (void)arg;
    while (sent < TSAN_TOTAL)
    {
        (void)keel_ringbuf_avail(&g_rb);
        if ((sent & 31u) == 0u)
        {
            if (keel_ringbuf_push(&g_rb, (uint8_t)(sent & 0xFFu)) == KEEL_OK)
            {
                sent++;
            }
        }
        else if ((sent & 3u) == 1u)
        {
            size_t chunk =
                (TSAN_TOTAL - sent < sizeof(batch)) ? (TSAN_TOTAL - sent) : sizeof(batch);
            for (size_t i = 0u; i < chunk; i++)
            {
                batch[i] = (uint8_t)((sent + i) & 0xFFu);
            }
            sent += keel_ringbuf_write(&g_rb, batch, chunk);
        }
        else
        {
            uint8_t *wptr = NULL;
            size_t span = keel_ringbuf_write_span(&g_rb, &wptr);
            if (span > 0u)
            {
                size_t chunk = (span < (TSAN_TOTAL - sent)) ? span : (TSAN_TOTAL - sent);
                if (chunk > 13u)
                {
                    chunk = 13u;
                }
                for (size_t i = 0u; i < chunk; i++)
                {
                    wptr[i] = (uint8_t)((sent + i) & 0xFFu);
                }
                keel_ringbuf_write_commit(&g_rb, chunk);
                sent += chunk;
            }
        }
    }
    return NULL;
}
static void *tsan_consumer(void *arg)
{
    size_t recvd = 0u;
    uint8_t batch[19];
    (void)arg;
    while (recvd < TSAN_TOTAL)
    {
        (void)keel_ringbuf_free(&g_rb);
        if ((recvd & 15u) == 0u)
        {
            uint8_t byte = 0u;
            if (keel_ringbuf_pop(&g_rb, &byte) == KEEL_OK)
            {
                TEST_ASSERT(byte == (uint8_t)(recvd & 0xFFu));
                recvd++;
            }
        }
        else if ((recvd & 3u) == 1u)
        {
            size_t got = keel_ringbuf_read(&g_rb, batch, sizeof(batch));
            for (size_t i = 0u; i < got; i++)
            {
                TEST_ASSERT(batch[i] == (uint8_t)((recvd + i) & 0xFFu));
            }
            recvd += got;
        }
        else
        {
            const uint8_t *rptr = NULL;
            size_t span = keel_ringbuf_read_span(&g_rb, &rptr);
            if (span > 0u)
            {
                for (size_t i = 0u; i < span; i++)
                {
                    TEST_ASSERT(rptr[i] == (uint8_t)((recvd + i) & 0xFFu));
                }
                keel_ringbuf_read_consume(&g_rb, span);
                recvd += span;
            }
        }
    }
    return NULL;
}
int main(void)
{
    pthread_t prod;
    pthread_t cons;
    TEST_ASSERT(keel_ringbuf_init(&g_rb, g_buf, sizeof(g_buf)) == KEEL_OK);
    g_rb.head = g_rb.tail = SIZE_MAX - 1024u;
    TEST_ASSERT(pthread_create(&prod, NULL, tsan_producer, NULL) == 0);
    TEST_ASSERT(pthread_create(&cons, NULL, tsan_consumer, NULL) == 0);
    TEST_ASSERT((pthread_join(prod, NULL) == 0) && (pthread_join(cons, NULL) == 0));
    TEST_ASSERT((keel_ringbuf_avail(&g_rb) == 0u) && (keel_ringbuf_free(&g_rb) == sizeof(g_buf)));
    (void)printf("All keel thread concurrency tests passed.\n");
    return 0;
}
