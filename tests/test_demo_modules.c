#include "bsp/keel_bsp.h"
#include "core/err.h"
#include "core/osal.h"
#include "core/types.h"
#include "drivers/demo_led.h"
#include "middleware/demo_kv.h"
#include "tests/test_harness.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef KEEL_USE_FREERTOS
#include "FreeRTOS.h"
#include "task.h"

KEEL_NORETURN void keel_bsp_fatal(keel_err_t err)
{
    KEEL_UNUSED(err);
    abort();
}
#endif

typedef struct
{
    bool level_high;
    uint32_t init_calls;
    uint32_t write_calls;
    uint32_t toggle_calls;
} test_led_hw_t;

static keel_err_t test_led_hw_init(void *ctx)
{
    test_led_hw_t *hw = (test_led_hw_t *)ctx;
    if (hw == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    hw->init_calls++;
    return KEEL_OK;
}

static keel_err_t test_led_hw_write(void *ctx, bool level_high)
{
    test_led_hw_t *hw = (test_led_hw_t *)ctx;
    if (hw == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    hw->level_high = level_high;
    hw->write_calls++;
    return KEEL_OK;
}

static keel_err_t test_led_hw_toggle(void *ctx)
{
    test_led_hw_t *hw = (test_led_hw_t *)ctx;
    if (hw == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    hw->level_high = !hw->level_high;
    hw->toggle_calls++;
    return KEEL_OK;
}

static void test_demo_led_driver(void)
{
    static const demo_led_ops_t ops_with_toggle = {
        .init = test_led_hw_init,
        .write = test_led_hw_write,
        .toggle = test_led_hw_toggle,
    };
    static const demo_led_ops_t ops_write_only = {
        .init = NULL,
        .write = test_led_hw_write,
        .toggle = NULL,
    };
    test_led_hw_t hw_hi = {false, 0u, 0u, 0u};
    test_led_hw_t hw_lo = {false, 0u, 0u, 0u};
    demo_led_t led_hi = {
        .ops = &ops_with_toggle,
        .ctx = &hw_hi,
        .active_low = false,
        .is_on = false,
    };
    demo_led_t led_lo = {
        .ops = &ops_write_only,
        .ctx = &hw_lo,
        .active_low = true,
        .is_on = false,
    };
    demo_led_t led_invalid = {
        .ops = NULL,
        .ctx = NULL,
        .active_low = false,
        .is_on = false,
    };

    TEST_ASSERT(demo_led_init(NULL) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(demo_led_init(&led_invalid) == KEEL_ERR_INVALID_ARG);

    TEST_ASSERT(demo_led_init(&led_hi) == KEEL_OK);
    TEST_ASSERT(hw_hi.init_calls == 1u);
    TEST_ASSERT(!hw_hi.level_high);
    TEST_ASSERT(!led_hi.is_on);

    TEST_ASSERT(demo_led_set(&led_hi, true) == KEEL_OK);
    TEST_ASSERT(hw_hi.level_high);
    TEST_ASSERT(led_hi.is_on);

    TEST_ASSERT(demo_led_toggle(&led_hi) == KEEL_OK);
    TEST_ASSERT(hw_hi.toggle_calls == 1u);
    TEST_ASSERT(!hw_hi.level_high);
    TEST_ASSERT(!led_hi.is_on);

    TEST_ASSERT(demo_led_init(&led_lo) == KEEL_OK);
    TEST_ASSERT(hw_lo.level_high);
    TEST_ASSERT(!led_lo.is_on);

    TEST_ASSERT(demo_led_set(&led_lo, true) == KEEL_OK);
    TEST_ASSERT(!hw_lo.level_high);
    TEST_ASSERT(led_lo.is_on);

    TEST_ASSERT(demo_led_toggle(&led_lo) == KEEL_OK);
    TEST_ASSERT(hw_lo.level_high);
    TEST_ASSERT(!led_lo.is_on);

    KEEL_IGNORE_RESULT(demo_led_toggle(&led_lo));
    TEST_ASSERT(!hw_lo.level_high);
    TEST_ASSERT(led_lo.is_on);
}

static void test_demo_kv_store(void)
{
    demo_kv_store_t kv;
    demo_kv_slot_t slots[2];
    uint32_t u32_val = 0u;
    uint8_t raw_in[3] = {0x11u, 0x22u, 0x33u};
    uint8_t raw_out[4] = {0u};
    size_t raw_len = 0u;

    TEST_ASSERT(demo_kv_store_init(NULL, slots, 2u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(demo_kv_store_init(&kv, NULL, 2u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(demo_kv_store_init(&kv, slots, 0u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(demo_kv_store_init(&kv, slots, 2u) == KEEL_OK);
    TEST_ASSERT(demo_kv_store_count(&kv) == 0u);

    TEST_ASSERT(demo_kv_set_u32(&kv, "", 1u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(demo_kv_set_u32(&kv, "k1", 42u) == KEEL_OK);
    TEST_ASSERT(demo_kv_get_u32(&kv, "k1", &u32_val) == KEEL_OK);
    TEST_ASSERT(u32_val == 42u);

    TEST_ASSERT(demo_kv_add_u32(&kv, "k1", 8u, &u32_val) == KEEL_OK);
    TEST_ASSERT(u32_val == 50u);

    TEST_ASSERT(demo_kv_set_bytes(&kv, "blob", raw_in, sizeof(raw_in)) == KEEL_OK);
    TEST_ASSERT(demo_kv_store_count(&kv) == 2u);
    TEST_ASSERT(demo_kv_set_u32(&kv, "overflow", 1u) == KEEL_ERR_NO_MEM);

    TEST_ASSERT(demo_kv_get_bytes(&kv, "blob", raw_out, 2u, &raw_len) == KEEL_ERR_BUFFER_TOO_SMALL);
    TEST_ASSERT(demo_kv_get_u32(&kv, "blob", &u32_val) == KEEL_ERR_STATE);
    TEST_ASSERT(demo_kv_add_u32(&kv, "blob", 1u, &u32_val) == KEEL_ERR_STATE);
    TEST_ASSERT(demo_kv_get_bytes(&kv, "blob", raw_out, sizeof(raw_out), &raw_len) == KEEL_OK);
    TEST_ASSERT((raw_len == sizeof(raw_in)) && (raw_out[0] == 0x11u) && (raw_out[2] == 0x33u));

    TEST_ASSERT(demo_kv_delete(&kv, "k1") == KEEL_OK);
    TEST_ASSERT(demo_kv_delete(&kv, "k1") == KEEL_ERR_NOT_FOUND);
    TEST_ASSERT(demo_kv_store_count(&kv) == 1u);
    TEST_ASSERT(demo_kv_get_u32(&kv, "k1", &u32_val) == KEEL_ERR_NOT_FOUND);
    TEST_ASSERT(demo_kv_add_u32(&kv, "k1", 1u, &u32_val) == KEEL_ERR_NOT_FOUND);

    TEST_ASSERT(demo_kv_store_clear(&kv) == KEEL_OK);
    TEST_ASSERT(demo_kv_store_count(&kv) == 0u);
}

#ifdef KEEL_USE_FREERTOS
#define TEST_KV_CONC_ITERS 200u
#define TEST_KV_STACK_WORDS 192u

static demo_kv_store_t g_conc_kv;
static demo_kv_slot_t g_conc_slots[2];
static keel_osal_sem_t g_conc_done_sem;
static StaticTask_t g_t1;
static StaticTask_t g_t2;
static StaticTask_t g_coord;
static StackType_t g_stack1[TEST_KV_STACK_WORDS];
static StackType_t g_stack2[TEST_KV_STACK_WORDS];
static StackType_t g_stack_coord[TEST_KV_STACK_WORDS];

static void test_kv_worker(void *arg)
{
    KEEL_UNUSED(arg);
    for (uint32_t i = 0u; i < TEST_KV_CONC_ITERS; i++)
    {
        TEST_ASSERT(demo_kv_add_u32(&g_conc_kv, "cnt", 1u, NULL) == KEEL_OK);
        if ((i & 7u) == 0u)
        {
            keel_osal_yield();
        }
    }
    TEST_ASSERT(keel_osal_sem_give(&g_conc_done_sem) == KEEL_OK);
    for (;;)
    {
        keel_osal_delay_ms(100u);
    }
}

static void test_kv_coord(void *arg)
{
    uint32_t final_val = 0u;

    KEEL_UNUSED(arg);
    TEST_ASSERT(keel_osal_sem_take(&g_conc_done_sem, 5000u) == KEEL_OK);
    TEST_ASSERT(keel_osal_sem_take(&g_conc_done_sem, 5000u) == KEEL_OK);
    TEST_ASSERT(demo_kv_get_u32(&g_conc_kv, "cnt", &final_val) == KEEL_OK);
    TEST_ASSERT(final_val == (TEST_KV_CONC_ITERS * 2u));
    vTaskEndScheduler();
    for (;;)
    {
        keel_osal_delay_ms(100u);
    }
}

static void test_demo_kv_rtos_concurrency(void)
{
    TEST_ASSERT(demo_kv_store_init(&g_conc_kv, g_conc_slots, 2u) == KEEL_OK);
    TEST_ASSERT(demo_kv_set_u32(&g_conc_kv, "cnt", 0u) == KEEL_OK);
    TEST_ASSERT(keel_osal_sem_init(&g_conc_done_sem, 0u, 2u) == KEEL_OK);

    TEST_ASSERT(xTaskCreateStatic(test_kv_worker, "kv1", TEST_KV_STACK_WORDS, NULL, 1u, g_stack1,
                                  &g_t1) != NULL);
    TEST_ASSERT(xTaskCreateStatic(test_kv_worker, "kv2", TEST_KV_STACK_WORDS, NULL, 1u, g_stack2,
                                  &g_t2) != NULL);
    TEST_ASSERT(xTaskCreateStatic(test_kv_coord, "kvc", TEST_KV_STACK_WORDS, NULL, 2u,
                                  g_stack_coord, &g_coord) != NULL);
    vTaskStartScheduler();
}
#else
static void test_demo_kv_rtos_concurrency(void)
{
}
#endif

int main(void)
{
    test_demo_led_driver();
    test_demo_kv_store();
    test_demo_kv_rtos_concurrency();
    (void)printf("All demo reference module tests passed.\n");
    return 0;
}
