#include "core/assert.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/ringbuf.h"
#include "core/types.h"
#include "drivers/led.h"
#include "hal/gpio.h"
#include "hal/time.h"
#include "hal/uart.h"
#include "host_port.h"
#include "hal/osal.h"
#include "middleware/kv.h"
#include "bsp/bsp.h"

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef KEEL_USE_FREERTOS
CORE_NORETURN void bsp_fatal(keel_err_t err)
{
    UNUSED(err);
    abort();
}
#endif

#define TEST_ASSERT(cond)                                                    \
    do                                                                       \
    {                                                                        \
        if (!(cond))                                                         \
        {                                                                    \
            (void)fprintf(stderr, "TEST_ASSERT failed: %s (%s:%d)\n", #cond, \
                          __FILE__, __LINE__);                               \
            abort();                                                         \
        }                                                                    \
    } while (0)

typedef struct
{
    char buf[512];
    size_t len;
    uint32_t calls;
} test_log_cap_t;

static jmp_buf g_assert_jmp;
static uint32_t g_assert_hits = 0u;

static void test_assert_hook(const char *file, uint32_t line, const char *expr)
{
    UNUSED(file);
    UNUSED(line);
    UNUSED(expr);
    g_assert_hits++;
    longjmp(g_assert_jmp, 1);
}

static void test_log_sink(const char *data, size_t len, const void *ctx)
{
    test_log_cap_t *cap = (test_log_cap_t *)(uintptr_t)ctx;
    TEST_ASSERT(cap != NULL);
    if (cap->len + len < sizeof(cap->buf))
    {
        memcpy(&cap->buf[cap->len], data, len);
        cap->len += len;
        cap->buf[cap->len] = '\0';
    }
    cap->calls++;
}

static uint32_t test_tick_42(void)
{
    return 42u;
}

static void test_err_str(void)
{
    TEST_ASSERT(strcmp(keel_err_str(KEEL_OK), "OK") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_FAIL), "FAIL") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_INVALID_ARG), "INVALID_ARG") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_TIMEOUT), "TIMEOUT") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_BUSY), "BUSY") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_NOT_SUPPORTED), "NOT_SUPPORTED") ==
                0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_NOT_INIT), "NOT_INIT") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_NO_MEM), "NO_MEM") == 0);
}

static void test_fw_info(void)
{
    const fw_info_t *info = fw_info_get();
    TEST_ASSERT(info != NULL);
    TEST_ASSERT(info->magic == FW_INFO_MAGIC);
    TEST_ASSERT(info->struct_version == 1u);
    TEST_ASSERT(strlen(info->board) > 0u);
    TEST_ASSERT(strlen(info->git_hash) > 0u);
}

static void test_log(void)
{
    static test_log_cap_t cap;
    static char long_msg[260];

    memset(&cap, 0, sizeof(cap));

    log_init(test_log_sink, &cap, test_tick_42);
    log_set_level(LOG_LEVEL_WARN);
    TEST_ASSERT(log_get_level() == LOG_LEVEL_WARN);

    LOG_I("t", "suppressed");
    TEST_ASSERT(cap.calls == 0u);

    LOG_W("t", "hello %d 0x%08lx %%", -7, 0x12ABul);
    TEST_ASSERT(cap.calls == 1u);
    TEST_ASSERT(strstr(cap.buf, "[    42][W][t] hello -7 0x000012ab %\r\n") !=
                NULL);

    memset(&cap, 0, sizeof(cap));
    memset(long_msg, 'A', sizeof(long_msg) - 1u);
    long_msg[sizeof(long_msg) - 1u] = '\0';
    LOG_E("tag", "%s", long_msg);
    TEST_ASSERT(cap.calls == 1u);
    TEST_ASSERT(cap.len == 192u);
    TEST_ASSERT(cap.buf[cap.len - 3u] == '~');
    TEST_ASSERT(cap.buf[cap.len - 2u] == '\r');
    TEST_ASSERT(cap.buf[cap.len - 1u] == '\n');

    log_init(NULL, NULL, NULL);
}

static void test_ringbuf(void)
{
    uint8_t storage[8];
    uint8_t out[8];
    ringbuf_t rb;
    uint8_t b = 0u;
    const uint8_t msg[5] = {1u, 2u, 3u, 4u, 5u};

    TEST_ASSERT(ringbuf_init(NULL, storage, sizeof(storage)) ==
                KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(ringbuf_init(&rb, NULL, sizeof(storage)) ==
                KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(ringbuf_init(&rb, storage, 0u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(ringbuf_init(&rb, storage, 1u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(ringbuf_init(&rb, storage, 6u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(ringbuf_init(&rb, storage, sizeof(storage)) == KEEL_OK);
    TEST_ASSERT(ringbuf_avail(&rb) == 0u);
    TEST_ASSERT(ringbuf_free(&rb) == 8u);
    TEST_ASSERT(ringbuf_pop(&rb, &b) == KEEL_ERR_BUSY);

    /* Exercise wraparound across multiple write/read cycles */
    for (uint8_t round = 0u; round < 4u; round++)
    {
        TEST_ASSERT(ringbuf_write(&rb, msg, 5u) == 5u);
        TEST_ASSERT(ringbuf_read(&rb, out, 5u) == 5u);
        TEST_ASSERT((out[0] == 1u) && (out[4] == 5u));
    }

    TEST_ASSERT(ringbuf_write(&rb, msg, 5u) == 5u);
    TEST_ASSERT(ringbuf_avail(&rb) == 5u);
    TEST_ASSERT(ringbuf_free(&rb) == 3u);
    TEST_ASSERT(ringbuf_write(&rb, msg, 5u) == 3u);
    TEST_ASSERT(ringbuf_push(&rb, 99u) == KEEL_ERR_NO_MEM);

    TEST_ASSERT(ringbuf_read(&rb, out, 4u) == 4u);
    TEST_ASSERT((out[0] == 1u) && (out[3] == 4u));
    TEST_ASSERT(ringbuf_write(&rb, msg, 4u) == 4u);
    TEST_ASSERT(ringbuf_avail(&rb) == 8u);

    ringbuf_clear(&rb);
    TEST_ASSERT(ringbuf_avail(&rb) == 0u);
}

static void test_led_and_gpio(void)
{
    static const hal_gpio_dev_t gpio_hi = {
        .name = "TEST_HI",
        .pin_id = 4u,
        .initial_high = false,
    };
    static const hal_gpio_dev_t gpio_lo = {
        .name = "TEST_LO",
        .pin_id = 5u,
        .initial_high = true,
    };
    static const drv_led_cfg_t led_hi = {
        .gpio = &gpio_hi,
        .active_low = false,
    };
    static const drv_led_cfg_t led_lo = {
        .gpio = &gpio_lo,
        .active_low = true,
    };
    hal_gpio_level_t lvl = HAL_GPIO_LEVEL_LOW;

    TEST_ASSERT(drv_led_init(NULL) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(drv_led_init(&led_hi) == KEEL_OK);
    TEST_ASSERT(hal_gpio_read(&gpio_hi, &lvl) == KEEL_OK);
    TEST_ASSERT(lvl == HAL_GPIO_LEVEL_LOW);

    TEST_ASSERT(drv_led_set(&led_hi, true) == KEEL_OK);
    TEST_ASSERT(hal_gpio_read(&gpio_hi, &lvl) == KEEL_OK);
    TEST_ASSERT(lvl == HAL_GPIO_LEVEL_HIGH);

    TEST_ASSERT(drv_led_toggle(&led_hi) == KEEL_OK);
    TEST_ASSERT(hal_gpio_read(&gpio_hi, &lvl) == KEEL_OK);
    TEST_ASSERT(lvl == HAL_GPIO_LEVEL_LOW);

    TEST_ASSERT(drv_led_init(&led_lo) == KEEL_OK);
    TEST_ASSERT(hal_gpio_read(&gpio_lo, &lvl) == KEEL_OK);
    TEST_ASSERT(lvl == HAL_GPIO_LEVEL_HIGH);

    TEST_ASSERT(drv_led_set(&led_lo, true) == KEEL_OK);
    TEST_ASSERT(hal_gpio_read(&gpio_lo, &lvl) == KEEL_OK);
    TEST_ASSERT(lvl == HAL_GPIO_LEVEL_LOW);
}

static void test_uart_and_time(void)
{
    uint8_t rx_buf[16];
    ringbuf_t rx_rb;
    const hal_uart_dev_t uart = {
        .id = 0u,
        .name = "test_uart",
        .rx_rb = &rx_rb,
    };
    const hal_uart_dev_t uart_tx_only = {
        .id = 1u,
        .name = "tx_only",
        .rx_rb = NULL,
    };
    const uint8_t payload[2] = {(uint8_t)'o', (uint8_t)'k'};
    uint8_t rx_out[4] = {0u};
    size_t nread = 0u;
    uint32_t last_wake = 0u;

    TEST_ASSERT(ringbuf_init(&rx_rb, rx_buf, sizeof(rx_buf)) == KEEL_OK);
    TEST_ASSERT(hal_uart_init(NULL, 115200u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(hal_uart_init(&uart, 115200u) == KEEL_OK);
    TEST_ASSERT(hal_uart_write(NULL, payload, 2u, 0u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(hal_uart_write(&uart, payload, 0u, 0u) == KEEL_OK);
    TEST_ASSERT(hal_uart_write(&uart, payload, 2u, 0u) == KEEL_OK);

    TEST_ASSERT(hal_uart_read(NULL, rx_out, 2u, &nread, 0u) ==
                KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(hal_uart_read(&uart, NULL, 2u, &nread, 0u) ==
                KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(hal_uart_read(&uart, rx_out, 2u, NULL, 0u) ==
                KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(hal_uart_read(&uart, rx_out, 0u, &nread, 0u) == KEEL_OK);
    TEST_ASSERT(hal_uart_read(&uart_tx_only, rx_out, 2u, &nread, 0u) ==
                KEEL_ERR_NOT_SUPPORTED);
    TEST_ASSERT(hal_uart_read(&uart, rx_out, 2u, &nread, 0u) ==
                KEEL_ERR_TIMEOUT);
    TEST_ASSERT(nread == 0u);
    TEST_ASSERT(ringbuf_write(&rx_rb, payload, 2u) == 2u);
    TEST_ASSERT(hal_uart_read(&uart, rx_out, 4u, &nread, 0u) == KEEL_OK);
    TEST_ASSERT(nread == 2u);
    TEST_ASSERT((rx_out[0] == (uint8_t)'o') && (rx_out[1] == (uint8_t)'k'));

    /* Deterministic fake-tick tests including UART read timeout & wraparound */
    host_time_set_fake_mode(true, 0xFFFFFFFCu);
    TEST_ASSERT(ringbuf_push(&rx_rb, (uint8_t)'A') == KEEL_OK);
    TEST_ASSERT(hal_uart_read(&uart, rx_out, 2u, &nread, 5u) ==
                KEEL_ERR_TIMEOUT);
    TEST_ASSERT((nread == 1u) && (rx_out[0] == (uint8_t)'A'));

    host_time_set_fake_mode(true, 0xFFFFFFFCu);
    last_wake = osal_get_tick_ms();
    host_time_advance_ms(2u);
    osal_delay_until(&last_wake, 10u);
    TEST_ASSERT(last_wake == 6u);
    TEST_ASSERT(osal_get_tick_ms() == 6u);

    /* Overrun case */
    host_time_advance_ms(25u);
    osal_delay_until(&last_wake, 10u);
    TEST_ASSERT(last_wake == 31u);
    host_time_set_fake_mode(false, 0u);

    TEST_ASSERT(hal_time_init() == KEEL_OK);
}

static void test_assert_mechanism(void)
{
    CORE_STATIC_ASSERT(sizeof(uint32_t) == 4u, "uint32_t must be 4 bytes");
    core_assert_set_handler(test_assert_hook);
    CORE_ASSERT(1u == 1u);
    TEST_ASSERT(g_assert_hits == 0u);

    if (setjmp(g_assert_jmp) == 0)
    {
        CORE_ASSERT(0u == 1u);
        TEST_ASSERT(0);
    }
    TEST_ASSERT(g_assert_hits == 1u);
    core_assert_set_handler(NULL);
}

static void test_kv_store(void)
{
    kv_store_t kv;
    kv_slot_t slots[2];
    uint32_t u32_val = 0u;
    uint8_t raw_in[4] = {0x11u, 0x22u, 0x33u, 0x44u};
    uint8_t raw_out[4] = {0u};
    size_t raw_len = 0u;

    TEST_ASSERT(kv_store_init(NULL, slots, 2u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(kv_store_init(&kv, NULL, 2u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(kv_store_init(&kv, slots, 0u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(kv_store_init(&kv, slots, 2u) == KEEL_OK);
    TEST_ASSERT(kv_store_count(&kv) == 0u);

    TEST_ASSERT(kv_set_u32(&kv, "", 1u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(kv_set_u32(&kv, "k1", 42u) == KEEL_OK);
    TEST_ASSERT(kv_get_u32(&kv, "k1", &u32_val) == KEEL_OK);
    TEST_ASSERT(u32_val == 42u);

    TEST_ASSERT(kv_add_u32(&kv, "k1", 8u, &u32_val) == KEEL_OK);
    TEST_ASSERT(u32_val == 50u);

    TEST_ASSERT(kv_set_bytes(&kv, "blob", raw_in, sizeof(raw_in)) == KEEL_OK);
    TEST_ASSERT(kv_store_count(&kv) == 2u);
    TEST_ASSERT(kv_set_u32(&kv, "overflow", 1u) == KEEL_ERR_NO_MEM);

    TEST_ASSERT(kv_get_bytes(&kv, "blob", raw_out, 2u, &raw_len) ==
                KEEL_ERR_NO_MEM);
    TEST_ASSERT(kv_get_bytes(&kv, "blob", raw_out, sizeof(raw_out), &raw_len) ==
                KEEL_OK);
    TEST_ASSERT((raw_len == sizeof(raw_in)) && (raw_out[0] == 0x11u) &&
                (raw_out[3] == 0x44u));

    TEST_ASSERT(kv_delete(&kv, "k1") == KEEL_OK);
    TEST_ASSERT(kv_store_count(&kv) == 1u);
    TEST_ASSERT(kv_get_u32(&kv, "k1", &u32_val) == KEEL_ERR_FAIL);

    TEST_ASSERT(kv_store_clear(&kv) == KEEL_OK);
    TEST_ASSERT(kv_store_count(&kv) == 0u);
}

static void test_osal_sync(void)
{
    osal_sem_t sem;
    osal_queue_t q;
    uint32_t q_buf[2] = {0u, 0u};
    uint32_t item = 0u;

    TEST_ASSERT(osal_sem_init(NULL, 0u, 1u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(osal_sem_init(&sem, 2u, 1u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(osal_sem_init(&sem, 0u, 2u) == KEEL_OK);
    TEST_ASSERT(osal_sem_take(&sem, 0u) == KEEL_ERR_TIMEOUT);
    TEST_ASSERT(osal_sem_give(&sem) == KEEL_OK);
    TEST_ASSERT(osal_sem_give_from_isr(&sem) == KEEL_OK);
    TEST_ASSERT(osal_sem_give(&sem) == KEEL_ERR_NO_MEM);
    TEST_ASSERT(osal_sem_take(&sem, 0u) == KEEL_OK);
    TEST_ASSERT(osal_sem_take(&sem, 0u) == KEEL_OK);
    TEST_ASSERT(osal_sem_take(&sem, 0u) == KEEL_ERR_TIMEOUT);

    TEST_ASSERT(osal_queue_init(&q, q_buf, sizeof(uint32_t), 2u) == KEEL_OK);
    item = 0xCAFEu;
    TEST_ASSERT(osal_queue_send_from_isr(&q, &item) == KEEL_OK);
    item = 0u;
    TEST_ASSERT(osal_queue_recv(&q, &item, 0u) == KEEL_OK);
    TEST_ASSERT(item == 0xCAFEu);

    /* Verify osal_mutex_unlock triggers CORE_ASSERT on invalid handle */
    g_assert_hits = 0u;
    core_assert_set_handler(test_assert_hook);
    if (setjmp(g_assert_jmp) == 0)
    {
        osal_mutex_unlock(NULL);
        TEST_ASSERT(0);
    }
    TEST_ASSERT(g_assert_hits == 1u);
    core_assert_set_handler(NULL);
}

#define TEST_CONC_ITERS 200u
#define TEST_CONC_STACK_WORDS 192u

static kv_store_t g_conc_kv;
static kv_slot_t g_conc_slots[2];
static osal_sem_t g_conc_done_sem;
static osal_task_t g_conc_t1;
static osal_task_t g_conc_t2;
static osal_task_t g_conc_coord;
static osal_stack_t g_conc_stack1[TEST_CONC_STACK_WORDS];
static osal_stack_t g_conc_stack2[TEST_CONC_STACK_WORDS];
static osal_stack_t g_conc_stack_coord[TEST_CONC_STACK_WORDS];

static void test_conc_worker(void *arg)
{
    UNUSED(arg);
    for (uint32_t i = 0u; i < TEST_CONC_ITERS; i++)
    {
        TEST_ASSERT(kv_add_u32(&g_conc_kv, "cnt", 1u, NULL) == KEEL_OK);
        if ((i & 7u) == 0u)
        {
            osal_yield();
        }
    }
    TEST_ASSERT(osal_sem_give(&g_conc_done_sem) == KEEL_OK);
    for (;;)
    {
        osal_delay_ms(100u);
    }
}

static void test_conc_coordinator(void *arg)
{
    uint32_t final_val = 0u;

    UNUSED(arg);
    TEST_ASSERT(osal_sem_take(&g_conc_done_sem, 5000u) == KEEL_OK);
    TEST_ASSERT(osal_sem_take(&g_conc_done_sem, 5000u) == KEEL_OK);
    TEST_ASSERT(kv_get_u32(&g_conc_kv, "cnt", &final_val) == KEEL_OK);
    TEST_ASSERT(final_val == (TEST_CONC_ITERS * 2u));
    osal_stop_scheduler();
    for (;;)
    {
        osal_delay_ms(100u);
    }
}

static void test_rtos_concurrency(void)
{
    const osal_task_cfg_t cfg1 = {
        .name = "w1",
        .entry = test_conc_worker,
        .arg = NULL,
        .stack_buf = g_conc_stack1,
        .stack_words = TEST_CONC_STACK_WORDS,
        .priority = 1u,
    };
    const osal_task_cfg_t cfg2 = {
        .name = "w2",
        .entry = test_conc_worker,
        .arg = NULL,
        .stack_buf = g_conc_stack2,
        .stack_words = TEST_CONC_STACK_WORDS,
        .priority = 1u,
    };
    const osal_task_cfg_t cfg_coord = {
        .name = "coord",
        .entry = test_conc_coordinator,
        .arg = NULL,
        .stack_buf = g_conc_stack_coord,
        .stack_words = TEST_CONC_STACK_WORDS,
        .priority = 2u,
    };

    if (!osal_has_multitask())
    {
        return;
    }

    TEST_ASSERT(kv_store_init(&g_conc_kv, g_conc_slots, 2u) == KEEL_OK);
    TEST_ASSERT(kv_set_u32(&g_conc_kv, "cnt", 0u) == KEEL_OK);
    TEST_ASSERT(osal_sem_init(&g_conc_done_sem, 0u, 2u) == KEEL_OK);
    TEST_ASSERT(osal_task_create(&g_conc_t1, &cfg1) == KEEL_OK);
    TEST_ASSERT(osal_task_create(&g_conc_t2, &cfg2) == KEEL_OK);
    TEST_ASSERT(osal_task_create(&g_conc_coord, &cfg_coord) == KEEL_OK);
    TEST_ASSERT(osal_start_scheduler() == KEEL_OK);
}

int main(void)
{
    test_assert_mechanism();
    test_err_str();
    test_fw_info();
    test_log();
    test_ringbuf();
    test_led_and_gpio();
    test_uart_and_time();
    test_kv_store();
    test_osal_sync();
    test_rtos_concurrency();
    (void)printf("All unit tests passed.\n");
    return 0;
}
