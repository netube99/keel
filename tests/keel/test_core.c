#include "core/assert.h"
#include "core/crc.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/reset.h"
#include "core/ringbuf.h"
#include "core/types.h"
#include "tests/keel/host_port.h"
#include "tests/keel/test_harness.h"
#include <inttypes.h>
#include <limits.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
typedef struct
{
    char buf[512];
    size_t len;
    uint32_t calls;
} test_log_cap_t;
static bool g_lock_allow = true, g_wfi_saw_masked;
static uint32_t g_lock_calls, g_unlock_calls, g_wfi_calls;
static volatile bool g_wfi_flag;
#ifndef KEEL_SANITIZER_TSAN
static jmp_buf g_assert_jmp;
static volatile uint32_t g_assert_hits, g_assert_line, g_assert_expected_line;
static const char *volatile g_assert_file;
static void test_assert_hook(const char *file, uint32_t line, void *ctx)
{
    (void)ctx;
    g_assert_hits++;
    g_assert_file = file;
    g_assert_line = line;
    longjmp(g_assert_jmp, 1);
}
#define TEST_EXPECT_ASSERT(stmt)                                      \
    do                                                                \
    {                                                                 \
        g_assert_hits = 0u;                                           \
        if (setjmp(g_assert_jmp) == 0)                                \
        {                                                             \
            stmt;                                                     \
        }                                                             \
        TEST_ASSERT(g_assert_hits == 1u);                             \
        TEST_ASSERT((g_assert_file != NULL) && (g_assert_line > 0u)); \
    } while (0)
#endif
static void test_log_sink(const char *data, size_t len, const void *ctx)
{
    test_log_cap_t *cap = (test_log_cap_t *)(uintptr_t)ctx;
    TEST_ASSERT((cap != NULL) && ((cap->len + len) < sizeof(cap->buf)));
    memcpy(&cap->buf[cap->len], data, len);
    cap->len += len;
    cap->buf[cap->len] = '\0';
    cap->calls++;
}
static bool test_log_lock_cb(void *ctx)
{
    (void)ctx;
    g_lock_calls++;
    return g_lock_allow;
}
static void test_log_unlock_cb(void *ctx)
{
    (void)ctx;
    g_unlock_calls++;
}
static void test_log_expect(test_log_cap_t *cap, const char *prefix, const char *head,
                            const char *payload)
{
    char expected[256];
    (void)snprintf(expected, sizeof(expected), "%s%s%s\r\n", prefix, head, payload);
    TEST_ASSERT((cap->calls == 1u) && (strcmp(cap->buf, expected) == 0));
    memset(cap, 0, sizeof(*cap));
}
static void test_basics(void)
{
    static const char *const err_names[] = {
        "OK",        "FAIL",          "INVALID_ARG",      "TIMEOUT",
        "BUSY",      "NOT_SUPPORTED", "NOT_INIT",         "NO_MEM",
        "NOT_FOUND", "EMPTY",         "BUFFER_TOO_SMALL", "IO",
        "CRC",       "STATE",         "ALREADY_EXISTS",   "FULL"};
    static const uint8_t vector[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    static const uint32_t rc_bits[] = {KEEL_RESET_STANDBY, KEEL_RESET_WDT,    KEEL_RESET_WWDT,
                                       KEEL_RESET_SW,      KEEL_RESET_BOR,    KEEL_RESET_POR,
                                       KEEL_RESET_PIN,     KEEL_RESET_LOW_PWR};
    static const char *const rc_names[] = {"STANDBY", "WDT", "WWDT", "SW",
                                           "BOR",     "POR", "NRST", "LOW_PWR"};
    const keel_fw_info_t *fw = keel_fw_info_get();
    uint32_t all = ~0u; /* unknown cause bits must not disturb priority order */
    for (int i = 0; i < (int)KEEL_ARRAY_SIZE(err_names); i++)
    {
        TEST_ASSERT(strcmp(keel_err_str((keel_err_t)(-i)), err_names[i]) == 0);
    }
    TEST_ASSERT(keel_crc32(vector, sizeof(vector)) == 0xCBF43926u);
    uint32_t acc =
        keel_crc32_update(keel_crc32_update(KEEL_CRC32_INIT, vector, 4u), &vector[4], 5u);
    TEST_ASSERT(~acc == 0xCBF43926u);
    TEST_ASSERT(keel_crc32_update(0x12345678u, NULL, 16u) == 0x12345678u);
    for (size_t i = 0u; i < KEEL_ARRAY_SIZE(rc_bits); i++)
    {
        TEST_ASSERT(strcmp(keel_reset_cause_str(rc_bits[i], NULL), rc_names[i]) == 0);
        TEST_ASSERT(strcmp(keel_reset_cause_str(all, NULL), rc_names[i]) == 0);
        all &= ~rc_bits[i];
    }
    TEST_ASSERT(strcmp(keel_reset_cause_str(KEEL_RESET_BOR | KEEL_RESET_POR, NULL), "BOR") == 0);
    TEST_ASSERT((strcmp(keel_reset_cause_str(KEEL_RESET_NONE, "custom"), "custom") == 0) &&
                (strcmp(keel_reset_cause_str(KEEL_RESET_NONE, NULL), "UNKNOWN") == 0));
    TEST_ASSERT((sizeof(keel_fw_info_t) == 64u) && (fw != NULL) && (fw == keel_fw_info_get()));
    TEST_ASSERT(fw->magic == KEEL_FW_INFO_MAGIC);
    TEST_ASSERT(memcmp(&fw->magic, "KEEL", 4u) == 0);
    TEST_ASSERT((strlen(fw->target) > 0u) && (strlen(fw->target) < sizeof(fw->target)));
    TEST_ASSERT((strlen(fw->board) > 0u) && (strlen(fw->board) < sizeof(fw->board)));
    TEST_ASSERT((strlen(fw->git_hash) > 0u) && (strlen(fw->git_hash) < sizeof(fw->git_hash)));
    TEST_ASSERT((strlen(fw->build_type) > 0u) && (strlen(fw->build_type) < sizeof(fw->build_type)));
    TEST_ASSERT(((fw->git_dirty == 0u) || (fw->git_dirty == 1u)) && (fw->reserved == 0u));
    TEST_ASSERT((fw->ver_major == 0u) && (fw->ver_minor == 0u) && (fw->ver_patch == 0u));
}
static void test_ringbuf(void)
{
    uint8_t storage[8], out[8], byte = 0u;
    uint8_t *wptr = NULL;
    const uint8_t *rptr = NULL;
    static const uint8_t msg[5] = {1u, 2u, 3u, 4u, 5u}, span3[3] = {0xAAu, 0xBBu, 0xCCu};
    keel_ringbuf_t rb;
    TEST_ASSERT((keel_ringbuf_init(NULL, storage, sizeof(storage)) == KEEL_ERR_INVALID_ARG) &&
                (keel_ringbuf_init(&rb, NULL, sizeof(storage)) == KEEL_ERR_INVALID_ARG));
    TEST_ASSERT((keel_ringbuf_init(&rb, storage, 0u) == KEEL_ERR_INVALID_ARG) &&
                (keel_ringbuf_init(&rb, storage, 1u) == KEEL_ERR_INVALID_ARG) &&
                (keel_ringbuf_init(&rb, storage, 6u) == KEEL_ERR_INVALID_ARG));
    TEST_ASSERT(keel_ringbuf_init(&rb, storage, sizeof(storage)) == KEEL_OK);
    TEST_ASSERT((keel_ringbuf_avail(&rb) == 0u) && (keel_ringbuf_free(&rb) == 8u) &&
                (keel_ringbuf_pop(&rb, &byte) == KEEL_ERR_EMPTY));
    TEST_ASSERT((keel_ringbuf_read_span(&rb, &rptr) == 0u) && (rptr == NULL));
    for (uint32_t round = 0u; round < 5u; round++)
    {
        TEST_ASSERT(keel_ringbuf_write(&rb, msg, sizeof(msg)) == sizeof(msg));
        TEST_ASSERT(keel_ringbuf_read(&rb, out, sizeof(out)) == sizeof(msg));
        TEST_ASSERT(memcmp(out, msg, sizeof(msg)) == 0);
    }
    TEST_ASSERT(keel_ringbuf_write(&rb, msg, sizeof(msg)) == 5u);
    TEST_ASSERT((keel_ringbuf_avail(&rb) == 5u) && (keel_ringbuf_free(&rb) == 3u));
    TEST_ASSERT((keel_ringbuf_write(&rb, msg, sizeof(msg)) == 3u) &&
                (keel_ringbuf_push(&rb, 0x99u) == KEEL_ERR_FULL));
    TEST_ASSERT((keel_ringbuf_write_span(&rb, &wptr) == 0u) && (wptr == NULL));
    TEST_ASSERT((keel_ringbuf_avail(&rb) == 8u) && (keel_ringbuf_read(&rb, out, 4u) == 4u));
    TEST_ASSERT(memcmp(out, msg, 4u) == 0);
    TEST_ASSERT((keel_ringbuf_pop(&rb, &byte) == KEEL_OK) && (byte == 5u));
    keel_ringbuf_clear(&rb);
    TEST_ASSERT((keel_ringbuf_avail(&rb) == 0u) && (keel_ringbuf_free(&rb) == 8u));
    TEST_ASSERT((rb.head == 0u) && (rb.tail == 0u) && (keel_ringbuf_write_span(&rb, &wptr) == 8u) &&
                (wptr == &storage[0]));
    TEST_ASSERT(keel_ringbuf_write(&rb, msg, 5u) == 5u);
    TEST_ASSERT(keel_ringbuf_read(&rb, out, 3u) == 3u);
    TEST_ASSERT((keel_ringbuf_write_span(&rb, &wptr) == 3u) && (wptr == &storage[5]));
    memcpy(wptr, span3, sizeof(span3));
    keel_ringbuf_write_commit(&rb, 3u);
    TEST_ASSERT((keel_ringbuf_write_span(&rb, &wptr) == 3u) && (wptr == &storage[0]));
    wptr[0] = 0xDDu;
    keel_ringbuf_write_commit(&rb, 1u);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 6u);
    TEST_ASSERT((keel_ringbuf_read_span(&rb, &rptr) == 5u) && (rptr == &storage[3]));
    TEST_ASSERT((rptr[0] == 4u) && (rptr[1] == 5u) && (rptr[2] == 0xAAu) && (rptr[4] == 0xCCu));
    keel_ringbuf_read_consume(&rb, 5u);
    TEST_ASSERT((keel_ringbuf_read_span(&rb, &rptr) == 1u) && (rptr == &storage[0]) &&
                (rptr[0] == 0xDDu));
    keel_ringbuf_read_consume(&rb, 1u);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 0u);
    rb.head = rb.tail = SIZE_MAX - 2u;
    TEST_ASSERT((keel_ringbuf_avail(&rb) == 0u) && (keel_ringbuf_free(&rb) == 8u));
    TEST_ASSERT(keel_ringbuf_write(&rb, msg, 5u) == 5u);
    TEST_ASSERT((keel_ringbuf_avail(&rb) == 5u) && (keel_ringbuf_free(&rb) == 3u));
    TEST_ASSERT((keel_ringbuf_push(&rb, 0xEEu) == KEEL_OK) && (keel_ringbuf_avail(&rb) == 6u));
    TEST_ASSERT((keel_ringbuf_read(&rb, out, 5u) == 5u) && (memcmp(out, msg, 5u) == 0));
    TEST_ASSERT((keel_ringbuf_pop(&rb, &byte) == KEEL_OK) && (byte == 0xEEu));
    TEST_ASSERT((keel_ringbuf_avail(&rb) == 0u) && (keel_ringbuf_free(&rb) == 8u));
    TEST_ASSERT((keel_ringbuf_write(&rb, msg, 0u) == 0u) &&
                (keel_ringbuf_read(&rb, out, 0u) == 0u));
    {
        const uint8_t *empty_ptr = NULL;
        size_t empty_len = keel_ringbuf_read_span(&rb, &empty_ptr);
        TEST_ASSERT((empty_len == 0u) && (empty_ptr == NULL));
        TEST_ASSERT((keel_ringbuf_read(&rb, NULL, empty_len) == 0u) &&
                    (keel_ringbuf_write(&rb, empty_ptr, empty_len) == 0u));
    }
    TEST_ASSERT(keel_ringbuf_write(&rb, msg, 5u) == 5u);
    TEST_ASSERT(keel_ringbuf_read(&rb, out, 5u) == 5u);
    TEST_ASSERT(keel_ringbuf_write(&rb, msg, 5u) == 5u);
    TEST_ASSERT((keel_ringbuf_read(&rb, out, 5u) == 5u) && (memcmp(out, msg, 5u) == 0));
    keel_ringbuf_clear(&rb);
    TEST_ASSERT((rb.head == 0u) && (rb.tail == 0u) && (keel_ringbuf_avail(&rb) == 0u) &&
                (keel_ringbuf_free(&rb) == 8u));
}
#ifndef KEEL_SANITIZER_TSAN
static void test_asserts(void)
{
    uint8_t storage[8];
    keel_ringbuf_t rb;
    void *volatile null_ptr = NULL;
    host_assert_set_hook(test_assert_hook, NULL);
    TEST_ASSERT(keel_ringbuf_init(&rb, storage, sizeof(storage)) == KEEL_OK);
    TEST_EXPECT_ASSERT(keel_ringbuf_avail((keel_ringbuf_t *)null_ptr));
    TEST_ASSERT(strstr(g_assert_file, "ringbuf.c") != NULL);
    TEST_EXPECT_ASSERT(keel_ringbuf_pop(&rb, (uint8_t *)null_ptr));
    g_assert_hits = 0u;
    KEEL_ASSERT(1 == 1);
    TEST_ASSERT(g_assert_hits == 0u);
    if (setjmp(g_assert_jmp) == 0)
    {
        g_assert_expected_line = (uint32_t)__LINE__ + 1u;
        KEEL_ASSERT(0);
    }
    TEST_ASSERT((g_assert_hits == 1u) && (g_assert_file != NULL));
    TEST_ASSERT(g_assert_line == g_assert_expected_line);
    host_assert_set_hook(NULL, NULL);
}
#endif
static void test_log(void)
{
    static test_log_cap_t cap, panic_cap;
    static char long_msg[260], prefix[32], payload[64];
    const char *volatile null_str = NULL;
    void *sample_ptr = (void *)(uintptr_t)0x1234u;
    void (*volatile raw_log)(keel_log_level_t, const char *, const char *, ...) = keel_log_printf;
#ifndef KEEL_USE_FREERTOS
    host_time_set_fake_mode(true, 42u);
    (void)snprintf(prefix, sizeof(prefix), "[000042]");
#else
    (void)snprintf(prefix, sizeof(prefix), "[%06lu]", (unsigned long)keel_tick_ms());
#endif
    keel_log_init(test_log_sink, &cap);
    keel_log_set_level(KEEL_LOG_LEVEL_WARN);
    TEST_ASSERT(keel_log_get_level() == KEEL_LOG_LEVEL_WARN);
    KEEL_LOG_I("t", "suppressed");
    keel_log_printf(KEEL_LOG_LEVEL_NONE, "t", "must_not_emit");
    TEST_ASSERT(cap.calls == 0u);
    KEEL_LOG_E("t", "d=%d i=%i u=%u x=%x X=%X c=%c s=%s l=%ld lu=%lu lx=%08lx w=%6lu %%", -42, 7,
               4000000000u, 0xABCu, 0xABCu, 'Z', null_str, -123456789L, 4000000000ul, 0x12ABul,
               123ul);
    test_log_expect(&cap, prefix, "[E][t] ",
                    "d=-42 i=7 u=4000000000 x=abc X=ABC c=Z s=(null) "
                    "l=-123456789 lu=4000000000 lx=000012ab w=   123 %");
    (void)snprintf(payload, sizeof(payload), "min=-2147483648 ptr=0x%0*" PRIxPTR,
                   (int)(2u * sizeof(void *)), (uintptr_t)sample_ptr);
    TEST_ASSERT(strlen(payload) == (22u + (2u * sizeof(void *))));
    KEEL_LOG_E("t", "min=%d ptr=%p", INT_MIN, sample_ptr);
    test_log_expect(&cap, prefix, "[E][t] ", payload);
    raw_log(KEEL_LOG_LEVEL_ERROR, "t", "pre=%q tail=%d", 123);
    test_log_expect(&cap, prefix, "[E][t] ", "pre=%q");
    raw_log(KEEL_LOG_LEVEL_ERROR, "t", "wide=%ls tail=%d", L"wide", 7);
    test_log_expect(&cap, prefix, "[E][t] ", "wide=%ls");
    memset(long_msg, 'A', sizeof(long_msg) - 1u); /* last byte stays NUL */
    KEEL_LOG_E("tag", "%s", long_msg);
    TEST_ASSERT((cap.calls == 1u) && (cap.len == 128u) && (cap.buf[125] == '~') &&
                (cap.buf[126] == '\r') && (cap.buf[127] == '\n'));
    memset(&cap, 0, sizeof(cap));
    keel_log_set_lock(test_log_lock_cb, test_log_unlock_cb, NULL);
    KEEL_LOG_E("lk", "locked");
    test_log_expect(&cap, prefix, "[E][lk] ", "locked");
    TEST_ASSERT((g_lock_calls == 1u) && (g_unlock_calls == 1u));
    g_lock_allow = false;
    KEEL_LOG_E("lk", "dropped");
    TEST_ASSERT((cap.calls == 0u) && (g_lock_calls == 2u) && (g_unlock_calls == 1u));
    keel_log_enter_panic_mode(test_log_sink, &panic_cap);
    KEEL_LOG_E("panic", "bypass_lock");
    test_log_expect(&panic_cap, "[000000]", "[E][panic] ", "bypass_lock");
    TEST_ASSERT((g_lock_calls == 2u) && (g_unlock_calls == 1u));
    keel_log_set_lock(NULL, NULL, NULL);
    keel_log_init(NULL, NULL);
    host_time_set_fake_mode(false, 0u);
}
static void test_wfi_hook(bool irq_was_masked, void *ctx)
{
    (void)ctx;
    g_wfi_calls++;
    g_wfi_saw_masked = (g_wfi_calls == 1u) ? irq_was_masked : (g_wfi_saw_masked && irq_was_masked);
    if (g_wfi_calls >= 2u)
    {
        g_wfi_flag = !host_irq_is_masked();
    }
}
static void test_port(void)
{
    uint32_t outer = 0u, inner = 0u;
    TEST_ASSERT(!host_irq_is_masked());
    outer = keel_irq_save();
    TEST_ASSERT((outer == 0u) && host_irq_is_masked());
    inner = keel_irq_save();
    TEST_ASSERT((inner == 1u) && host_irq_is_masked());
    keel_irq_restore(inner);
    TEST_ASSERT(host_irq_is_masked());
    keel_irq_restore(outer);
    TEST_ASSERT(!host_irq_is_masked());
    host_irq_set_wfi_hook(test_wfi_hook, NULL);
    g_wfi_flag = false;
    g_wfi_calls = 0u;
    g_wfi_saw_masked = true;
    for (;;)
    {
        outer = keel_irq_save();
        if (g_wfi_flag)
        {
            keel_irq_restore(outer);
            break;
        }
        keel_wfi_from_irq_disabled(outer);
    }
    TEST_ASSERT((g_wfi_calls == 2u) && g_wfi_saw_masked && !host_irq_is_masked());
    outer = keel_irq_save();
    inner = keel_irq_save();
    g_wfi_calls = 0u;
    g_wfi_saw_masked = false;
    keel_wfi_from_irq_disabled(inner);
    TEST_ASSERT((g_wfi_calls == 1u) && g_wfi_saw_masked && host_irq_is_masked());
    keel_irq_restore(inner);
    keel_irq_restore(outer);
    host_irq_set_wfi_hook(NULL, NULL);
    TEST_ASSERT(!host_irq_is_masked());
}
static void test_tick_elapsed(void)
{
#ifdef KEEL_USE_FREERTOS
    TEST_ASSERT(keel_tick_elapsed(keel_tick_ms(), 0u));
#else
    host_time_set_fake_mode(true, 0xFFFFFFFCu);
    uint32_t start = keel_tick_ms();
    TEST_ASSERT((start == 0xFFFFFFFCu) && keel_tick_elapsed(start, 0u) &&
                !keel_tick_elapsed(start, 5u));
    host_time_advance_ms(4u);
    TEST_ASSERT((keel_tick_ms() == 0u) && keel_tick_elapsed(start, 4u) &&
                !keel_tick_elapsed(start, 5u));
    host_time_advance_ms(1u);
    TEST_ASSERT((keel_tick_ms() == 1u) && keel_tick_elapsed(start, 5u));
    keel_delay_ms(7u);
    TEST_ASSERT(keel_tick_ms() == 8u);
    host_time_set_fake_mode(false, 0u);
#endif
}
int main(void)
{
    test_basics();
    test_ringbuf();
#ifndef KEEL_SANITIZER_TSAN
    test_asserts();
#endif
    test_log();
    test_port();
    test_tick_elapsed();
    (void)printf("All keel core tests passed.\n");
    return 0;
}
