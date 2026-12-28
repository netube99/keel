#include "core/port.h"
#include "core/assert.h"
#include "tests/keel/host_port.h"
#include <errno.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static bool g_irq_masked, g_fake_mode;
static uint32_t g_fake_ms;
static host_wfi_hook_t g_wfi_hook;
static void *g_wfi_ctx;
static host_assert_hook_t g_assert_hook;
static void *g_assert_ctx;
void host_time_set_fake_mode(bool enabled, uint32_t initial_ms)
{
    g_fake_mode = enabled;
    g_fake_ms = initial_ms;
}
void host_time_advance_ms(uint32_t delta_ms)
{
    g_fake_ms += delta_ms;
}
void host_irq_set_wfi_hook(host_wfi_hook_t hook, void *ctx)
{
    g_wfi_hook = hook;
    g_wfi_ctx = ctx;
}
bool host_irq_is_masked(void)
{
    return g_irq_masked;
}
void host_assert_set_hook(host_assert_hook_t hook, void *ctx)
{
    g_assert_hook = hook;
    g_assert_ctx = ctx;
}
uint32_t keel_irq_save(void)
{
    uint32_t prior = g_irq_masked;
    g_irq_masked = true;
    return prior;
}
void keel_irq_restore(uint32_t state)
{
    g_irq_masked = (state != 0u);
}
void keel_wfi_from_irq_disabled(uint32_t saved_state)
{
    bool was_masked = g_irq_masked;

    g_irq_masked = (saved_state != 0u);
    if (g_wfi_hook != NULL)
    {
        g_wfi_hook(was_masked, g_wfi_ctx);
        return;
    }
    (void)sched_yield();
}
#ifndef KEEL_USE_FREERTOS
uint32_t keel_tick_ms(void)
{
    struct timespec now = {0, 0};
    static _Atomic uint32_t g_start_ms = 0u;
    static _Atomic int g_start_state = 0; /* 0=unlatched, 1=latching, 2=ready */
    uint64_t now_ms = 0u;
    uint32_t start_ms = 0u;

    if (g_fake_mode)
    {
        return g_fake_ms;
    }
    (void)clock_gettime(CLOCK_MONOTONIC, &now);
    now_ms = ((uint64_t)now.tv_sec * 1000u) + ((uint64_t)now.tv_nsec / 1000000u);
    int state = atomic_load_explicit(&g_start_state, memory_order_acquire);
    if (state != 2)
    {
        int expected = 0;
        if (atomic_compare_exchange_strong_explicit(&g_start_state, &expected, 1,
                                                    memory_order_acq_rel, memory_order_acquire))
        {
            atomic_store_explicit(&g_start_ms, (uint32_t)now_ms, memory_order_relaxed);
            atomic_store_explicit(&g_start_state, 2, memory_order_release);
            start_ms = (uint32_t)now_ms;
        }
        else
        {
            while (atomic_load_explicit(&g_start_state, memory_order_acquire) != 2)
            {
                (void)sched_yield();
            }
            start_ms = atomic_load_explicit(&g_start_ms, memory_order_relaxed);
        }
    }
    else
    {
        start_ms = atomic_load_explicit(&g_start_ms, memory_order_relaxed);
    }
    return (uint32_t)now_ms - start_ms;
}
void keel_delay_ms(uint32_t ms)
{
    struct timespec req = {(time_t)(ms / 1000u), (long)((ms % 1000u) * 1000000u)};
    while (!g_fake_mode && (nanosleep(&req, &req) == -1) && (errno == EINTR))
    {
    }
    g_fake_ms += g_fake_mode ? ms : 0u;
}
#endif
void keel_assert_fail(const char *file, uint32_t line)
{
    if (g_assert_hook != NULL)
    {
        g_assert_hook(file, line, g_assert_ctx);
    }
    (void)fprintf(stderr, "assert %s:%lu\n", (file != NULL) ? file : "?", (unsigned long)line);
    abort();
}
