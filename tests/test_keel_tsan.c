#include "core/log.h"
#include "core/ringbuf.h"
#include "core/types.h"
#include "tests/test_harness.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define TSAN_RB_TOTAL_BYTES 200000u
#define TSAN_LOG_ITERS 500u
#define TSAN_LOG_THREADS 4u

static keel_ringbuf_t g_tsan_rb;
static uint8_t g_tsan_rb_buf[64];

static pthread_mutex_t g_tsan_log_mtx = PTHREAD_MUTEX_INITIALIZER;
static _Atomic uint32_t g_tsan_log_lines = 0u;
static _Atomic uint32_t g_tsan_panic_lines = 0u;

static void *tsan_rb_producer(void *arg)
{
    size_t sent = 0u;

    KEEL_UNUSED(arg);
    while (sent < TSAN_RB_TOTAL_BYTES)
    {
        if ((sent & 31u) == 0u)
        {
            if (keel_ringbuf_push(&g_tsan_rb, (uint8_t)(sent & 0xFFu)) == KEEL_OK)
            {
                sent++;
            }
        }
        else
        {
            uint8_t *wptr = NULL;
            size_t span = keel_ringbuf_write_span(&g_tsan_rb, &wptr);
            if (span > 0u)
            {
                size_t rem = TSAN_RB_TOTAL_BYTES - sent;
                size_t chunk = (span < rem) ? span : rem;
                if (chunk > 13u)
                {
                    chunk = 13u;
                }
                for (size_t i = 0u; i < chunk; i++)
                {
                    wptr[i] = (uint8_t)((sent + i) & 0xFFu);
                }
                keel_ringbuf_write_commit(&g_tsan_rb, chunk);
                sent += chunk;
            }
        }
    }
    return NULL;
}

static void *tsan_rb_consumer(void *arg)
{
    size_t recvd = 0u;

    KEEL_UNUSED(arg);
    while (recvd < TSAN_RB_TOTAL_BYTES)
    {
        if ((recvd & 15u) == 0u)
        {
            uint8_t b = 0u;
            if (keel_ringbuf_pop(&g_tsan_rb, &b) == KEEL_OK)
            {
                TEST_ASSERT(b == (uint8_t)(recvd & 0xFFu));
                recvd++;
            }
        }
        else
        {
            const uint8_t *rptr = NULL;
            size_t span = keel_ringbuf_read_span(&g_tsan_rb, &rptr);
            if (span > 0u)
            {
                for (size_t i = 0u; i < span; i++)
                {
                    TEST_ASSERT(rptr[i] == (uint8_t)((recvd + i) & 0xFFu));
                }
                keel_ringbuf_read_consume(&g_tsan_rb, span);
                recvd += span;
            }
        }
    }
    return NULL;
}

static void test_tsan_ringbuf_spsc_wraparound(void)
{
    pthread_t prod = 0;
    pthread_t cons = 0;

    TEST_ASSERT(keel_ringbuf_init(&g_tsan_rb, g_tsan_rb_buf, sizeof(g_tsan_rb_buf)) == KEEL_OK);
    /* Start near SIZE_MAX so concurrent SPSC threads wrap head/tail across SIZE_MAX -> 0 */
    atomic_store_explicit(&g_tsan_rb.head, SIZE_MAX - 1024u, memory_order_relaxed);
    atomic_store_explicit(&g_tsan_rb.tail, SIZE_MAX - 1024u, memory_order_relaxed);

    TEST_ASSERT(pthread_create(&prod, NULL, tsan_rb_producer, NULL) == 0);
    TEST_ASSERT(pthread_create(&cons, NULL, tsan_rb_consumer, NULL) == 0);
    TEST_ASSERT(pthread_join(prod, NULL) == 0);
    TEST_ASSERT(pthread_join(cons, NULL) == 0);
    TEST_ASSERT(keel_ringbuf_avail(&g_tsan_rb) == 0u);
}

static bool tsan_log_lock(void *ctx)
{
    pthread_mutex_t *mtx = (pthread_mutex_t *)ctx;
    return (pthread_mutex_lock(mtx) == 0);
}

static void tsan_log_unlock(void *ctx)
{
    pthread_mutex_t *mtx = (pthread_mutex_t *)ctx;
    (void)pthread_mutex_unlock(mtx);
}

static void tsan_log_sink(const char *data, size_t len, const void *ctx)
{
    KEEL_UNUSED(ctx);
    if ((data != NULL) && (len > 0u))
    {
        (void)atomic_fetch_add_explicit(&g_tsan_log_lines, 1u, memory_order_relaxed);
    }
}

static void tsan_panic_sink(const char *data, size_t len, const void *ctx)
{
    KEEL_UNUSED(ctx);
    if ((data != NULL) && (len > 0u))
    {
        (void)atomic_fetch_add_explicit(&g_tsan_panic_lines, 1u, memory_order_relaxed);
    }
}

static void *tsan_log_worker(void *arg)
{
    uintptr_t tid = (uintptr_t)arg;

    for (uint32_t i = 0u; i < TSAN_LOG_ITERS; i++)
    {
        KEEL_LOG_E("tsan", "t=%zu i=%lu", (size_t)tid, (unsigned long)i);
        KEEL_LOG_I("tsan", "info=%lu", (unsigned long)i);
    }
    return NULL;
}

static void *tsan_log_mutator(void *arg)
{
    KEEL_UNUSED(arg);
    for (uint32_t i = 0u; i < TSAN_LOG_ITERS; i++)
    {
        keel_log_set_level(((i & 1u) == 0u) ? KEEL_LOG_LEVEL_DEBUG : KEEL_LOG_LEVEL_ERROR);
    }
    keel_log_enter_panic_mode(tsan_panic_sink, NULL);
    KEEL_LOG_E("panic", "entered");
    return NULL;
}

static void test_tsan_log_concurrency(void)
{
    pthread_t workers[TSAN_LOG_THREADS] = {0};
    pthread_t mutator = 0;

    atomic_store_explicit(&g_tsan_log_lines, 0u, memory_order_relaxed);
    atomic_store_explicit(&g_tsan_panic_lines, 0u, memory_order_relaxed);

    keel_log_init(tsan_log_sink, NULL, NULL);
    keel_log_set_lock(tsan_log_lock, tsan_log_unlock, &g_tsan_log_mtx);
    keel_log_set_level(KEEL_LOG_LEVEL_INFO);

    for (uintptr_t i = 0u; i < TSAN_LOG_THREADS; i++)
    {
        TEST_ASSERT(pthread_create(&workers[i], NULL, tsan_log_worker, (void *)i) == 0);
    }
    TEST_ASSERT(pthread_create(&mutator, NULL, tsan_log_mutator, NULL) == 0);

    for (uintptr_t i = 0u; i < TSAN_LOG_THREADS; i++)
    {
        TEST_ASSERT(pthread_join(workers[i], NULL) == 0);
    }
    TEST_ASSERT(pthread_join(mutator, NULL) == 0);

    TEST_ASSERT((atomic_load_explicit(&g_tsan_log_lines, memory_order_relaxed) +
                 atomic_load_explicit(&g_tsan_panic_lines, memory_order_relaxed)) > 0u);
    TEST_ASSERT(atomic_load_explicit(&g_tsan_panic_lines, memory_order_relaxed) >= 1u);

    keel_log_set_lock(NULL, NULL, NULL);
    keel_log_init(NULL, NULL, NULL);
}

int main(void)
{
    test_tsan_ringbuf_spsc_wraparound();
    test_tsan_log_concurrency();
    (void)printf("All keel thread concurrency tests passed.\n");
    return 0;
}
