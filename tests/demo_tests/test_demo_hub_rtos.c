#include "middleware/demo_telemetry.h"
#include "middleware/rtos/demo_hub_svc.h"
#include "tests/keel/test_harness.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stdatomic.h>
#include <stdio.h>

static demo_telemetry_t g_telem;
static demo_hub_svc_t g_hub;
static StaticTask_t g_driver_tcb;
static StackType_t g_driver_stack[DEMO_HUB_TASK_STACK_WORDS];
static _Atomic uint32_t g_seen_events = 0u;

static void on_hub_event(const demo_hub_event_t *ev, const demo_telemetry_snapshot_t *snap,
                         void *ctx)
{
    KEEL_UNUSED(ctx);
    if (ev->type == DEMO_HUB_EVT_SAMPLE)
    {
        TEST_ASSERT(snap->sample_count > 0u);
        TEST_ASSERT((snap->flags & DEMO_TELEM_FLAG_RTOS_HUB) != 0u);
    }
    (void)atomic_fetch_add(&g_seen_events, 1u);
}

static void hub_driver_task(void *arg)
{
    demo_telemetry_snapshot_t snap;
    demo_telemetry_snapshot_t decoded;
    uint8_t frame[DEMO_TELEM_FRAME_SIZE] = {0u};

    KEEL_UNUSED(arg);
    for (uint32_t i = 0u; i < 4u; i++)
    {
        demo_hub_event_t ev = {
            .type = DEMO_HUB_EVT_SAMPLE,
            .temp_deci_c = (int16_t)(290 + (int16_t)i),
            .vdd_mv = 3300u,
            .noise_deci_db = -580,
        };
        TEST_ASSERT(demo_hub_svc_post(&g_hub, &ev, 50u) == KEEL_OK);
    }
    {
        demo_hub_event_t btn = {.type = DEMO_HUB_EVT_BUTTON};
        TEST_ASSERT(demo_hub_svc_post(&g_hub, &btn, 50u) == KEEL_OK);
    }

    for (uint32_t tries = 0u; (tries < 200u) && (atomic_load(&g_seen_events) < 5u); tries++)
    {
        vTaskDelay(pdMS_TO_TICKS(5u));
    }

    TEST_ASSERT(atomic_load(&g_seen_events) == 5u);
    TEST_ASSERT(g_hub.button_presses == 1u);
    TEST_ASSERT(g_hub.dropped_events == 0u);

    TEST_ASSERT(demo_telemetry_snapshot(&g_telem, &snap, frame, sizeof(frame)) == KEEL_OK);
    TEST_ASSERT(snap.sample_count == 4u);
    TEST_ASSERT(snap.min_temp_deci_c == 290);
    TEST_ASSERT(snap.max_temp_deci_c == 293);
    TEST_ASSERT(demo_telemetry_decode_frame(frame, sizeof(frame), &decoded) == KEEL_OK);
    TEST_ASSERT(decoded.extra_metric == -580);

    vTaskEndScheduler();
}

int main(void)
{
    demo_telemetry_init(&g_telem, 0u);
    TEST_ASSERT(demo_hub_svc_start(&g_hub, &g_telem, tskIDLE_PRIORITY + 2u, on_hub_event, NULL) ==
                KEEL_OK);
    TEST_ASSERT(xTaskCreateStatic(hub_driver_task, "drv", DEMO_HUB_TASK_STACK_WORDS, NULL,
                                  tskIDLE_PRIORITY + 1u, g_driver_stack, &g_driver_tcb) != NULL);
    vTaskStartScheduler();

    TEST_ASSERT(atomic_load(&g_seen_events) == 5u);
    (void)printf("All demo Zone B RTOS hub tests passed.\n");
    return 0;
}
