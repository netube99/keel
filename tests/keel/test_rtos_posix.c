#include "core/log.h"
#include "core/port.h"
#include "tests/keel/host_port.h"
#include "tests/keel/test_harness.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"
#include <setjmp.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#define RTOS_ITEMS 4u
static StaticTask_t g_tx_tcb, g_rx_tcb;
static StackType_t g_tx_stack[configMINIMAL_STACK_SIZE], g_rx_stack[configMINIMAL_STACK_SIZE];
static StaticQueue_t g_queue_ctl;
static uint8_t g_queue_buf[RTOS_ITEMS * sizeof(uint32_t)] KEEL_ALIGNED(8);
static StaticSemaphore_t g_mutex_ctl;
static QueueHandle_t g_queue;
static SemaphoreHandle_t g_mutex;
static _Atomic uint32_t g_lines, g_bad, g_locks, g_unlocks;
static jmp_buf g_jmp;
static uint32_t g_line;
static void rtos_assert_hook(const char *file, uint32_t line, void *ctx)
{
    TEST_ASSERT((file != NULL) && (ctx == NULL));
    g_line = line;
    longjmp(g_jmp, 1);
}
static void rtos_log_sink(const char *data, size_t len, const void *ctx)
{
    bool ok = (ctx == NULL) && (data != NULL) && (len >= 2u) && (data[len - 2u] == '\r') &&
              (data[len - 1u] == '\n') && (memchr(data, '\r', len - 2u) == NULL) &&
              (memchr(data, '\n', len - 2u) == NULL);
    (void)atomic_fetch_add(&g_bad, ok ? 0u : 1u);
    (void)atomic_fetch_add(&g_lines, 1u);
}
static bool rtos_log_lock(void *ctx)
{
    (void)atomic_fetch_add(&g_locks, 1u);
    return (xSemaphoreTake((SemaphoreHandle_t)ctx, portMAX_DELAY) == pdTRUE);
}
static void rtos_log_unlock(void *ctx)
{
    (void)atomic_fetch_add(&g_unlocks, 1u);
    TEST_ASSERT(xSemaphoreGive((SemaphoreHandle_t)ctx) == pdTRUE);
}
static void rtos_sender_task(void *arg)
{
    uint32_t tick_ms = keel_tick_ms();
    uint32_t rtos_ms = (uint32_t)xTaskGetTickCount() * (1000u / (uint32_t)configTICK_RATE_HZ);
    (void)arg;
    for (uint32_t i = 0u; (i < 1000u) && (tick_ms != rtos_ms); i++)
    {
        tick_ms = keel_tick_ms();
        rtos_ms = (uint32_t)xTaskGetTickCount() * (1000u / (uint32_t)configTICK_RATE_HZ);
    }
    TEST_ASSERT(tick_ms == rtos_ms);
    tick_ms = keel_tick_ms();
    keel_delay_ms(0u);
    keel_delay_ms(5u);
    TEST_ASSERT((uint32_t)(keel_tick_ms() - tick_ms) >= 5u);
    for (uint32_t i = 0u; i < RTOS_ITEMS; i++)
    {
        uint32_t item = keel_tick_ms();
        TEST_ASSERT(xQueueSend(g_queue, &item, portMAX_DELAY) == pdTRUE);
        KEEL_LOG_I("tx", "sent seq=%lu tick=%lu", (unsigned long)i, (unsigned long)item);
        vTaskDelay(pdMS_TO_TICKS(10u));
    }
    vTaskSuspend(NULL);
}
static void rtos_receiver_task(void *arg)
{
    uint32_t last_tick = 0u;
    (void)arg;
    for (uint32_t i = 0u; i < RTOS_ITEMS; i++)
    {
        uint32_t tick_ms = 0u;
        TEST_ASSERT(xQueueReceive(g_queue, &tick_ms, portMAX_DELAY) == pdTRUE);
        TEST_ASSERT((int32_t)(tick_ms - last_tick) >= 0);
        last_tick = tick_ms;
        KEEL_LOG_I("rx", "recv seq=%lu tick=%lu", (unsigned long)i, (unsigned long)tick_ms);
    }
    TEST_ASSERT((atomic_load(&g_lines) == (2u * RTOS_ITEMS)) && (atomic_load(&g_locks) > 0u) &&
                (atomic_load(&g_bad) == 0u) && (atomic_load(&g_locks) == atomic_load(&g_unlocks)));
    vTaskEndScheduler();
}
int main(void)
{
    TEST_ASSERT(keel_tick_ms() == 0u);
    host_assert_set_hook(rtos_assert_hook, NULL);
    if (setjmp(g_jmp) == 0)
    {
        keel_delay_ms(1u);
    }
    TEST_ASSERT(g_line > 0u);
    host_assert_set_hook(NULL, NULL);
    g_queue = xQueueCreateStatic(RTOS_ITEMS, sizeof(uint32_t), g_queue_buf, &g_queue_ctl);
    g_mutex = xSemaphoreCreateMutexStatic(&g_mutex_ctl);
    TEST_ASSERT((g_queue != NULL) && (g_mutex != NULL));
    keel_log_init(rtos_log_sink, NULL);
    keel_log_set_lock(rtos_log_lock, rtos_log_unlock, g_mutex);
    TEST_ASSERT(xTaskCreateStatic(rtos_sender_task, "tx", configMINIMAL_STACK_SIZE, NULL,
                                  tskIDLE_PRIORITY + 2u, g_tx_stack, &g_tx_tcb) != NULL);
    TEST_ASSERT(xTaskCreateStatic(rtos_receiver_task, "rx", configMINIMAL_STACK_SIZE, NULL,
                                  tskIDLE_PRIORITY + 1u, g_rx_stack, &g_rx_tcb) != NULL);
    vTaskStartScheduler();
    TEST_ASSERT((atomic_load(&g_lines) == (2u * RTOS_ITEMS)) && (atomic_load(&g_locks) > 0u) &&
                (atomic_load(&g_bad) == 0u) && (atomic_load(&g_locks) == atomic_load(&g_unlocks)));
    (void)printf("All keel RTOS POSIX tests passed.\n");
    return 0;
}
