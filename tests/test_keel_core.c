#include "bsp/keel_bsp.h"
#include "core/assert.h"
#include "core/boot_handoff.h"
#include "core/crc.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/osal.h"
#include "core/reset.h"
#include "core/ringbuf.h"
#include "core/types.h"
#include "host_port.h"
#include "tests/test_harness.h"

#include <limits.h>
#include <setjmp.h>
#include <stdatomic.h>
#include <string.h>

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
    char buf[512];
    size_t len;
    uint32_t calls;
} test_log_cap_t;

typedef struct
{
    bool allow;
    uint32_t lock_calls;
    uint32_t unlock_calls;
} test_log_lock_state_t;

typedef struct
{
    keel_osal_sem_t *sem;
    uint32_t wfi_calls;
    uint32_t give_on_call;
    uint32_t step_ms;
    bool all_masked;
} test_wfi_state_t;

#ifndef KEEL_SANITIZER_TSAN
static jmp_buf g_assert_jmp;
static uint32_t g_assert_hits = 0u;

static void test_assert_hook(const char *file, uint32_t line, const char *expr)
{
    KEEL_UNUSED(file);
    KEEL_UNUSED(line);
    KEEL_UNUSED(expr);
    g_assert_hits++;
    longjmp(g_assert_jmp, 1);
}
#endif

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

static bool test_log_lock_fn(void *ctx)
{
    test_log_lock_state_t *st = (test_log_lock_state_t *)ctx;
    TEST_ASSERT(st != NULL);
    st->lock_calls++;
    return st->allow;
}

static void test_log_unlock_fn(void *ctx)
{
    test_log_lock_state_t *st = (test_log_lock_state_t *)ctx;
    TEST_ASSERT(st != NULL);
    st->unlock_calls++;
}

static uint32_t test_tick_42(void)
{
    return 42u;
}

static void test_wfi_sim_isr(bool irq_was_masked, void *ctx)
{
    test_wfi_state_t *st = (test_wfi_state_t *)ctx;

    TEST_ASSERT(st != NULL);
    if (!irq_was_masked)
    {
        st->all_masked = false;
    }
    st->wfi_calls++;
    if (st->step_ms > 0u)
    {
        host_time_advance_ms(st->step_ms);
    }
    if ((st->sem != NULL) && (st->give_on_call > 0u) && (st->wfi_calls == st->give_on_call))
    {
        TEST_ASSERT(keel_osal_sem_give_from_isr(st->sem) == KEEL_OK);
    }
}

static void test_err_str(void)
{
    TEST_ASSERT(strcmp(keel_err_str(KEEL_OK), "OK") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_FAIL), "FAIL") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_INVALID_ARG), "INVALID_ARG") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_TIMEOUT), "TIMEOUT") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_BUSY), "BUSY") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_NOT_SUPPORTED), "NOT_SUPPORTED") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_NOT_INIT), "NOT_INIT") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_NO_MEM), "NO_MEM") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_NOT_FOUND), "NOT_FOUND") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_EMPTY), "EMPTY") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_BUFFER_TOO_SMALL), "BUFFER_TOO_SMALL") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_IO), "IO") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_CRC), "CRC") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_STATE), "STATE") == 0);
    TEST_ASSERT(strcmp(keel_err_str(KEEL_ERR_ALREADY_EXISTS), "ALREADY_EXISTS") == 0);
}

static void test_fw_info_and_reset(void)
{
    const keel_fw_info_t *info = keel_fw_info_get();
    keel_fw_info_t decoded;
    uint8_t raw[144];
    uint16_t wire_size = 0u;
    uint16_t bad_abi = 2u;
    size_t time_len = 0u;

    TEST_ASSERT(info != NULL);
    TEST_ASSERT(info->magic == KEEL_FW_INFO_MAGIC);
    TEST_ASSERT(info->abi_major == KEEL_FW_INFO_ABI_MAJOR);
    TEST_ASSERT(info->struct_size == sizeof(keel_fw_info_t));
    TEST_ASSERT(KEEL_FW_INFO_HAS_FIELD(info, build_time));
    TEST_ASSERT(info->fw_id > 0u);
    TEST_ASSERT(strlen(info->target) > 0u);
    TEST_ASSERT(strlen(info->board) > 0u);
    TEST_ASSERT(strlen(info->git_hash) > 0u);
    time_len = strlen(info->build_time);
    TEST_ASSERT((time_len > 0u) && ((info->build_time[time_len - 1u] == 'Z') ||
                                    (strcmp(info->build_time, "unknown") == 0)));

    /* Unterminated fixed string fields in raw flash must be forced NUL-terminated */
    (void)memset(raw, 'X', sizeof(raw));
    (void)memcpy(raw, info, sizeof(*info));
    (void)memset(&raw[offsetof(keel_fw_info_t, target)], 'A', sizeof(info->target));
    (void)memset(&raw[offsetof(keel_fw_info_t, board)], 'B', sizeof(info->board));
    (void)memset(&raw[offsetof(keel_fw_info_t, board_rev)], 'C', sizeof(info->board_rev));
    (void)memset(&raw[offsetof(keel_fw_info_t, git_hash)], 'D', sizeof(info->git_hash));
    (void)memset(&raw[offsetof(keel_fw_info_t, build_type)], 'E', sizeof(info->build_type));
    (void)memset(&raw[offsetof(keel_fw_info_t, build_time)], 'F', sizeof(info->build_time));
    TEST_ASSERT(keel_fw_info_decode_raw(raw, sizeof(*info), &decoded));
    TEST_ASSERT(strlen(decoded.target) == (sizeof(decoded.target) - 1u));
    TEST_ASSERT(strlen(decoded.board) == (sizeof(decoded.board) - 1u));
    TEST_ASSERT(strlen(decoded.board_rev) == (sizeof(decoded.board_rev) - 1u));
    TEST_ASSERT(strlen(decoded.git_hash) == (sizeof(decoded.git_hash) - 1u));
    TEST_ASSERT(strlen(decoded.build_type) == (sizeof(decoded.build_type) - 1u));
    TEST_ASSERT(strlen(decoded.build_time) == (sizeof(decoded.build_time) - 1u));

    /* Short older peer: trailing omitted fields must zero-initialize */
    wire_size = 40u; /* header + target[16] only */
    (void)memcpy(&raw[6], &wire_size, sizeof(wire_size));
    TEST_ASSERT(keel_fw_info_decode_raw(raw, sizeof(*info), &decoded));
    TEST_ASSERT(decoded.struct_size == 40u);
    TEST_ASSERT(KEEL_FW_INFO_HAS_FIELD(&decoded, target));
    TEST_ASSERT(!KEEL_FW_INFO_HAS_FIELD(&decoded, board));
    TEST_ASSERT(decoded.board[0] == '\0');
    TEST_ASSERT(decoded.build_time[0] == '\0');

    /* Forward compatibility: newer larger peer decodes known prefix and keeps wire struct_size */
    wire_size = 144u;
    (void)memcpy(&raw[6], &wire_size, sizeof(wire_size));
    TEST_ASSERT(keel_fw_info_decode_raw(raw, sizeof(raw), &decoded));
    TEST_ASSERT(decoded.struct_size == 144u);

    /* Reject truncated buffer, unaligned/undersized struct_size, or incompatible abi_major */
    TEST_ASSERT(!keel_fw_info_decode_raw(raw, sizeof(*info), &decoded));
    wire_size = 20u;
    (void)memcpy(&raw[6], &wire_size, sizeof(wire_size));
    TEST_ASSERT(!keel_fw_info_decode_raw(raw, sizeof(*info), &decoded));
    wire_size = 26u;
    (void)memcpy(&raw[6], &wire_size, sizeof(wire_size));
    TEST_ASSERT(!keel_fw_info_decode_raw(raw, sizeof(*info), &decoded));
    (void)memcpy(raw, info, sizeof(*info));
    (void)memcpy(&raw[4], &bad_abi, sizeof(bad_abi));
    TEST_ASSERT(!keel_fw_info_decode_raw(raw, sizeof(*info), &decoded));

    /* IEEE 802.3 CRC32 standard check vector & reset cause mapping */
    TEST_ASSERT(keel_crc32((const uint8_t *)"123456789", 9u) == 0xCBF43926u);
    TEST_ASSERT(
        strcmp(keel_reset_cause_str(KEEL_RESET_STANDBY | KEEL_RESET_POR, NULL), "STANDBY") == 0);
    TEST_ASSERT(strcmp(keel_reset_cause_str(KEEL_RESET_NONE, "custom"), "custom") == 0);
    TEST_ASSERT(strcmp(keel_reset_cause_str(KEEL_RESET_NONE, NULL), "UNKNOWN") == 0);
}

static void test_boot_handoff_abi(void)
{
    /* Frozen V1.0 Golden Bytes (52 bytes, little-endian, CRC32 = 0xFBF42186) */
    static const uint8_t golden_v1[KEEL_BOOT_HANDOFF_V1_SIZE] = {
        0x54u, 0x4Fu, 0x42u, 0x4Bu, 0xABu, 0xB0u, 0xBDu, 0xB4u, 0x01u, 0x00u, 0x34u, 0x00u, 0x01u,
        0x00u, 0x00u, 0x00u, 0x86u, 0x21u, 0xF4u, 0xFBu, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x08u, 0x0Bu, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x02u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x78u, 0x56u, 0x34u, 0x12u,
    };
    keel_boot_handoff_t pkt;
    keel_boot_handoff_t decoded;
    uint8_t oversized[64];
    uint8_t short_buf[32];
    uint8_t noise[KEEL_BOOT_HANDOFF_MAX_SIZE];
    uint16_t wire_size = 0u;
    uint32_t crc = 0u;
    keel_boot_token_t tok = {
        .target_slot_id = 3u,
        .mode = (uint8_t)KEEL_BOOT_TOKEN_MODE_STANDBY_FAST,
        .attempts = 2u,
        .flags = KEEL_BOOT_TOKEN_FLAG_CONFIRMED,
    };
    keel_boot_token_t tok_out = {0u, 0u, 0u, 0u};
    uint32_t raw_tok = 0u;

    /* 1. Golden V1.0 wire bytes decode identically */
    TEST_ASSERT(keel_boot_handoff_validate_raw(golden_v1, sizeof(golden_v1), &wire_size));
    TEST_ASSERT(wire_size == KEEL_BOOT_HANDOFF_V1_SIZE);
    TEST_ASSERT(keel_boot_handoff_decode_raw(golden_v1, sizeof(golden_v1), &decoded));
    TEST_ASSERT(decoded.flags == KEEL_BOOT_HANDOFF_FLAG_HANDED_OFF);
    TEST_ASSERT(decoded.reset_cause == KEEL_RESET_POR);
    TEST_ASSERT(decoded.reset_raw == 0x08000000u);
    TEST_ASSERT(decoded.boot_caps == 0x0000000Bu);
    TEST_ASSERT(decoded.boot_ver_major == 1u);
    TEST_ASSERT(decoded.active_slot_id == KEEL_FW_ID_APP);
    TEST_ASSERT(decoded.boot_attempts == 1u);
    TEST_ASSERT(decoded.cmd_arg == 0x12345678u);
    TEST_ASSERT(KEEL_BOOT_HANDOFF_HAS_FIELD(&decoded, cmd_arg));

    /* 2. Re-sealing the same fields reproduces the exact golden wire bytes */
    keel_boot_handoff_init(&pkt);
    pkt.flags = KEEL_BOOT_HANDOFF_FLAG_HANDED_OFF;
    pkt.reset_cause = KEEL_RESET_POR;
    pkt.reset_raw = 0x08000000u;
    pkt.boot_caps = 0x0000000Bu;
    pkt.boot_ver_major = 1u;
    pkt.active_slot_id = KEEL_FW_ID_APP;
    pkt.boot_attempts = 1u;
    pkt.cmd_arg = 0x12345678u;
    keel_boot_handoff_seal(&pkt);
    TEST_ASSERT(memcmp(&pkt, golden_v1, sizeof(golden_v1)) == 0);

    /* 3. Forward compatibility: Old Boot (52 B) reads New App (64 B appended fields) */
    (void)memset(oversized, 0x5Au, sizeof(oversized));
    (void)memcpy(oversized, golden_v1, sizeof(golden_v1));
    {
        uint16_t ext_size = 64u;
        (void)memcpy(&oversized[10], &ext_size, sizeof(ext_size));
        crc = keel_boot_handoff_crc32_raw(oversized, ext_size);
        (void)memcpy(&oversized[16], &crc, sizeof(crc));
    }
    TEST_ASSERT(keel_boot_handoff_decode_raw(oversized, sizeof(oversized), &decoded));
    TEST_ASSERT(decoded.struct_size == 64u);
    TEST_ASSERT(decoded.cmd_arg == 0x12345678u);
    TEST_ASSERT(KEEL_BOOT_HANDOFF_HAS_FIELD(&decoded, cmd_arg));

    /* 4. Backward compatibility: New reader handles shorter older packet (32 B) */
    (void)memcpy(short_buf, golden_v1, sizeof(short_buf));
    {
        uint16_t old_size = 32u;
        (void)memcpy(&short_buf[10], &old_size, sizeof(old_size));
        crc = keel_boot_handoff_crc32_raw(short_buf, old_size);
        (void)memcpy(&short_buf[16], &crc, sizeof(crc));
    }
    TEST_ASSERT(keel_boot_handoff_decode_raw(short_buf, sizeof(short_buf), &decoded));
    TEST_ASSERT(decoded.struct_size == 32u);
    TEST_ASSERT(KEEL_BOOT_HANDOFF_HAS_FIELD(&decoded, boot_caps));
    TEST_ASSERT(!KEEL_BOOT_HANDOFF_HAS_FIELD(&decoded, cmd_arg));
    TEST_ASSERT(decoded.cmd_arg == 0u);

    /* 5. Negative tests: bit flip, wrong abi_major, cold-boot 0xA5 noise */
    oversized[24] ^= 0x01u;
    TEST_ASSERT(!keel_boot_handoff_validate_raw(oversized, sizeof(oversized), NULL));

    (void)memcpy(oversized, golden_v1, sizeof(golden_v1));
    {
        uint16_t bad_major = 2u;
        (void)memcpy(&oversized[8], &bad_major, sizeof(bad_major));
        crc = keel_boot_handoff_crc32_raw(oversized, KEEL_BOOT_HANDOFF_V1_SIZE);
        (void)memcpy(&oversized[16], &crc, sizeof(crc));
    }
    TEST_ASSERT(!keel_boot_handoff_validate_raw(oversized, KEEL_BOOT_HANDOFF_V1_SIZE, NULL));

    (void)memset(noise, 0xA5, sizeof(noise));
    TEST_ASSERT(!keel_boot_handoff_validate_raw(noise, sizeof(noise), NULL));

    /* 6. Tier-1 Backup Token encode/decode and corruption rejection */
    raw_tok = keel_boot_token_encode(&tok);
    TEST_ASSERT(keel_boot_token_decode(raw_tok, ~raw_tok, &tok_out));
    TEST_ASSERT(tok_out.target_slot_id == 3u);
    TEST_ASSERT(tok_out.mode == (uint8_t)KEEL_BOOT_TOKEN_MODE_STANDBY_FAST);
    TEST_ASSERT(tok_out.attempts == 2u);
    TEST_ASSERT(tok_out.flags == KEEL_BOOT_TOKEN_FLAG_CONFIRMED);
    TEST_ASSERT(!keel_boot_token_decode(raw_tok, ~raw_tok ^ 1u, &tok_out));
    TEST_ASSERT(!keel_boot_token_decode(0u, ~0u, &tok_out));
}

static void test_log(void)
{
    static test_log_cap_t cap;
    static test_log_cap_t panic_cap;
    static char long_msg[260];
    test_log_lock_state_t lock_st = {true, 0u, 0u};

    memset(&cap, 0, sizeof(cap));
    memset(&panic_cap, 0, sizeof(panic_cap));

    keel_log_init(test_log_sink, &cap, test_tick_42);
    keel_log_set_level(KEEL_LOG_LEVEL_WARN);
    TEST_ASSERT(keel_log_get_level() == KEEL_LOG_LEVEL_WARN);

    KEEL_LOG_I("t", "suppressed");
    TEST_ASSERT(cap.calls == 0u);

    /* KEEL_LOG_LEVEL_NONE passed directly must never emit output */
    keel_log_printf(KEEL_LOG_LEVEL_NONE, "t", "must_not_emit");
    TEST_ASSERT(cap.calls == 0u);

    /* Unknown format specifier must abort formatting early to avoid va_list misalignment */
    {
        void (*volatile raw_log)(keel_log_level_t, const char *, const char *, ...) =
            keel_log_printf;

        memset(&cap, 0, sizeof(cap));
        raw_log(KEEL_LOG_LEVEL_ERROR, "t", "pre=%q tail=%d", 123);
        TEST_ASSERT(cap.calls == 1u);
        TEST_ASSERT(strstr(cap.buf, "pre=%q\r\n") != NULL);
        TEST_ASSERT(strstr(cap.buf, "tail=") == NULL);
        memset(&cap, 0, sizeof(cap));
    }

    /* Verify standard & extended C17 specifiers (%zu, %lld, %.4s, %-5s, INT_MIN) */
    KEEL_LOG_W("t", "z=%zu ll=%lld s=%.4s %-5s tail=%d", (size_t)1234u, -9876543210LL, "abcdef",
               "hi", 77);
    TEST_ASSERT(cap.calls == 1u);
    TEST_ASSERT(strstr(cap.buf, "[    42][W][t] z=1234 ll=-9876543210 s=abcd hi    tail=77\r\n") !=
                NULL);

    /* Verify %p, %c, %u, %X, %hh, %h, %t, %j specifiers and width/precision saturation */
    {
        void *sample_ptr = (void *)(uintptr_t)0x1234u;
        ptrdiff_t diff_val = -17;
        intmax_t imax_val = -42;
        uintmax_t umax_val = 99u;

        memset(&cap, 0, sizeof(cap));
        KEEL_LOG_W("t", "c=%c u=%u X=%04X hh=%hhd hhu=%hhu h=%hd hu=%hu", 'Z', 4294967295u, 0x0ABCu,
                   (signed char)-5, (unsigned char)250u, (short)-123, (unsigned short)456u);
        TEST_ASSERT(cap.calls == 1u);
        TEST_ASSERT(strstr(cap.buf, "c=Z u=4294967295 X=0ABC hh=-5 hhu=250 h=-123 hu=456\r\n") !=
                    NULL);

        memset(&cap, 0, sizeof(cap));
        KEEL_LOG_W("t", "t=%td j=%jd ju=%ju p=%p", diff_val, imax_val, umax_val, sample_ptr);
        TEST_ASSERT(cap.calls == 1u);
        TEST_ASSERT(strstr(cap.buf, "t=-17 j=-42 ju=99 p=0x") != NULL);
        TEST_ASSERT(strstr(cap.buf, "1234\r\n") != NULL);

        /* Huge width/precision (> UINT16_MAX) must saturate cleanly instead of wrapping */
        memset(&cap, 0, sizeof(cap));
        KEEL_LOG_E("t", "%99999s", "x");
        TEST_ASSERT(cap.calls == 1u);
        TEST_ASSERT(cap.len == 128u);
        TEST_ASSERT(cap.buf[cap.len - 3u] == '~');

        memset(&cap, 0, sizeof(cap));
        KEEL_LOG_E("t", "%.99999s", "ok");
        TEST_ASSERT(cap.calls == 1u);
        TEST_ASSERT(strstr(cap.buf, "] ok\r\n") != NULL);
    }

    {
        const char *volatile null_str = NULL;
        memset(&cap, 0, sizeof(cap));
        KEEL_LOG_E("t", "min=%d null=%s hex=0x%08lx %%", INT_MIN, null_str, 0x12ABul);
        TEST_ASSERT(cap.calls == 1u);
        TEST_ASSERT(strstr(cap.buf, "min=-2147483648 null=(null) hex=0x000012ab %\r\n") != NULL);
    }

    /* Truncation check at lean default 128-byte line buffer */
    memset(&cap, 0, sizeof(cap));
    memset(long_msg, 'A', sizeof(long_msg) - 1u);
    long_msg[sizeof(long_msg) - 1u] = '\0';
    KEEL_LOG_E("tag", "%s", long_msg);
    TEST_ASSERT(cap.calls == 1u);
    TEST_ASSERT(cap.len == 128u);
    TEST_ASSERT(cap.buf[cap.len - 3u] == '~');
    TEST_ASSERT(cap.buf[cap.len - 2u] == '\r');
    TEST_ASSERT(cap.buf[cap.len - 1u] == '\n');

    /* Serialization lock hook & lockless panic mode bypass */
    memset(&cap, 0, sizeof(cap));
    keel_log_set_lock(test_log_lock_fn, test_log_unlock_fn, &lock_st);
    KEEL_LOG_E("lk", "ok");
    TEST_ASSERT((cap.calls == 1u) && (lock_st.lock_calls == 1u) && (lock_st.unlock_calls == 1u));

    lock_st.allow = false;
    KEEL_LOG_E("lk", "dropped");
    TEST_ASSERT((cap.calls == 1u) && (lock_st.lock_calls == 2u) && (lock_st.unlock_calls == 1u));

    keel_log_enter_panic_mode(test_log_sink, &panic_cap);
    KEEL_LOG_E("panic", "bypass_lock");
    TEST_ASSERT((panic_cap.calls == 1u) && (lock_st.lock_calls == 2u));
    TEST_ASSERT(strstr(panic_cap.buf, "bypass_lock") != NULL);

    keel_log_set_lock(NULL, NULL, NULL);
    keel_log_init(NULL, NULL, NULL);
}

static void test_ringbuf(void)
{
    uint8_t storage[8];
    uint8_t out[8];
    keel_ringbuf_t rb;
    uint8_t b = 0u;
    const uint8_t msg[5] = {1u, 2u, 3u, 4u, 5u};
    uint8_t *wptr = NULL;
    const uint8_t *rptr = NULL;
    size_t span = 0u;

    TEST_ASSERT(keel_ringbuf_init(NULL, storage, sizeof(storage)) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(keel_ringbuf_init(&rb, NULL, sizeof(storage)) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(keel_ringbuf_init(&rb, storage, 0u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(keel_ringbuf_init(&rb, storage, 1u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(keel_ringbuf_init(&rb, storage, 6u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(keel_ringbuf_init(&rb, storage, sizeof(storage)) == KEEL_OK);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 0u);
    TEST_ASSERT(keel_ringbuf_free(&rb) == 8u);
    TEST_ASSERT(keel_ringbuf_pop(&rb, &b) == KEEL_ERR_EMPTY);

    /* Exercise 2-segment memcpy wraparound across multiple write/read cycles */
    for (uint8_t round = 0u; round < 5u; round++)
    {
        TEST_ASSERT(keel_ringbuf_write(&rb, msg, 5u) == 5u);
        TEST_ASSERT(keel_ringbuf_read(&rb, out, 5u) == 5u);
        TEST_ASSERT((out[0] == 1u) && (out[1] == 2u) && (out[4] == 5u));
    }

    TEST_ASSERT(keel_ringbuf_write(&rb, msg, 5u) == 5u);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 5u);
    TEST_ASSERT(keel_ringbuf_free(&rb) == 3u);
    TEST_ASSERT(keel_ringbuf_write(&rb, msg, 5u) == 3u);
    TEST_ASSERT(keel_ringbuf_push(&rb, 99u) == KEEL_ERR_NO_MEM);

    TEST_ASSERT(keel_ringbuf_read(&rb, out, 4u) == 4u);
    TEST_ASSERT((out[0] == 1u) && (out[3] == 4u));
    TEST_ASSERT(keel_ringbuf_write(&rb, msg, 4u) == 4u);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 8u);

    /* Zero-copy DMA span API across wraparound */
    keel_ringbuf_clear(&rb);
    TEST_ASSERT(keel_ringbuf_write(&rb, msg, 5u) == 5u);
    TEST_ASSERT(keel_ringbuf_read(&rb, out, 3u) == 3u);
    span = keel_ringbuf_write_span(&rb, &wptr);
    TEST_ASSERT((span == 3u) && (wptr == &storage[5]));
    wptr[0] = 0xAAu;
    wptr[1] = 0xBBu;
    wptr[2] = 0xCCu;
    keel_ringbuf_write_commit(&rb, 3u);
    span = keel_ringbuf_write_span(&rb, &wptr);
    TEST_ASSERT((span == 3u) && (wptr == &storage[0]));
    wptr[0] = 0xDDu;
    keel_ringbuf_write_commit(&rb, 1u);

    span = keel_ringbuf_read_span(&rb, &rptr);
    TEST_ASSERT((span == 5u) && (rptr == &storage[3]));
    TEST_ASSERT((rptr[0] == 4u) && (rptr[1] == 5u) && (rptr[2] == 0xAAu) && (rptr[4] == 0xCCu));
    keel_ringbuf_read_consume(&rb, 5u);
    span = keel_ringbuf_read_span(&rb, &rptr);
    TEST_ASSERT((span == 1u) && (rptr == &storage[0]) && (rptr[0] == 0xDDu));
    keel_ringbuf_read_consume(&rb, 1u);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 0u);

    /* Explicit SIZE_MAX wraparound boundary test for head/tail unsigned arithmetic */
    atomic_store_explicit(&rb.head, SIZE_MAX - 2u, memory_order_relaxed);
    atomic_store_explicit(&rb.tail, SIZE_MAX - 2u, memory_order_relaxed);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 0u);
    TEST_ASSERT(keel_ringbuf_free(&rb) == 8u);
    TEST_ASSERT(keel_ringbuf_write(&rb, msg, 5u) == 5u);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 5u);
    TEST_ASSERT(keel_ringbuf_free(&rb) == 3u);
    TEST_ASSERT(keel_ringbuf_push(&rb, 0xEEu) == KEEL_OK);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 6u);
    TEST_ASSERT(keel_ringbuf_read(&rb, out, 5u) == 5u);
    TEST_ASSERT((out[0] == 1u) && (out[4] == 5u));
    TEST_ASSERT(keel_ringbuf_pop(&rb, &b) == KEEL_OK);
    TEST_ASSERT(b == 0xEEu);
    TEST_ASSERT(keel_ringbuf_avail(&rb) == 0u);
    KEEL_IGNORE_RESULT(keel_ringbuf_init(&rb, storage, sizeof(storage)));
}

static void test_time_and_osal_delay(void)
{
    uint32_t last_wake = 0u;

    /* Deterministic fake-tick tests including 32-bit wraparound */
    host_time_set_fake_mode(true, 0xFFFFFFFCu);
    last_wake = keel_osal_get_tick_ms();
    host_time_advance_ms(2u);
    keel_osal_delay_until(&last_wake, 10u);
    TEST_ASSERT(last_wake == 6u);
    TEST_ASSERT(keel_osal_get_tick_ms() == 6u);

    /* 1 ms periodic loop must advance exactly +1 tick per cycle with zero +1 jitter */
    for (uint32_t step = 1u; step <= 5u; step++)
    {
        keel_osal_delay_until(&last_wake, 1u);
        TEST_ASSERT(last_wake == (6u + step));
        TEST_ASSERT(keel_osal_get_tick_ms() == (6u + step));
    }

    /* Overrun case */
    host_time_advance_ms(25u);
    keel_osal_delay_until(&last_wake, 10u);
    TEST_ASSERT(last_wake == 36u);
    host_time_set_fake_mode(false, 0u);

    TEST_ASSERT(host_time_init() == KEEL_OK);
}

static void test_assert_mechanism(void)
{
    KEEL_STATIC_ASSERT(sizeof(uint32_t) == 4u, "uint32_t must be 4 bytes");
#ifndef KEEL_SANITIZER_TSAN
    keel_assert_set_handler(test_assert_hook);
    KEEL_ASSERT(1u == 1u);
    TEST_ASSERT(g_assert_hits == 0u);

    if (setjmp(g_assert_jmp) == 0)
    {
        KEEL_ASSERT(0u == 1u);
        TEST_ASSERT(0);
    }
    TEST_ASSERT(g_assert_hits == 1u);
    keel_assert_set_handler(NULL);
#endif
}

static void test_osal_sync(void)
{
    keel_osal_sem_t sem;
    test_wfi_state_t wfi_st = {NULL, 0u, 0u, 0u, true};

#ifndef KEEL_USE_FREERTOS
    /* Baremetal OSAL storage must stay compact (no 104-byte FreeRTOS bloat) */
    KEEL_STATIC_ASSERT(sizeof(keel_osal_mutex_t) <= (2u * sizeof(uintptr_t)),
                       "baremetal keel_osal_mutex_t unexpectedly bloated");
#endif

    TEST_ASSERT(keel_osal_sem_init(NULL, 0u, 1u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(keel_osal_sem_init(&sem, 2u, 1u) == KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(keel_osal_sem_init(&sem, 0u, 2u) == KEEL_OK);
    TEST_ASSERT(keel_osal_sem_take(&sem, 0u) == KEEL_ERR_TIMEOUT);
    TEST_ASSERT(keel_osal_sem_give(&sem) == KEEL_OK);
    TEST_ASSERT(keel_osal_sem_give_from_isr(&sem) == KEEL_OK);
    TEST_ASSERT(keel_osal_sem_give(&sem) == KEEL_ERR_NO_MEM);
    TEST_ASSERT(keel_osal_sem_take(&sem, 0u) == KEEL_OK);
    TEST_ASSERT(keel_osal_sem_take(&sem, 0u) == KEEL_OK);
    TEST_ASSERT(keel_osal_sem_take(&sem, 0u) == KEEL_ERR_TIMEOUT);

    /* Contract test 1: IRQ-masked WFI eliminates lost wakeups */
    host_time_set_fake_mode(true, 100u);
    wfi_st.sem = &sem;
    wfi_st.wfi_calls = 0u;
    wfi_st.give_on_call = 1u;
    wfi_st.step_ms = 1u;
    wfi_st.all_masked = true;
    host_osal_set_wfi_hook(test_wfi_sim_isr, &wfi_st);
    TEST_ASSERT(keel_osal_sem_take(&sem, 50u) == KEEL_OK);
    TEST_ASSERT(wfi_st.wfi_calls == 1u);
    TEST_ASSERT(wfi_st.all_masked);
    TEST_ASSERT(!host_osal_is_irq_masked());

    /* Contract test 2: Pre-scheduler timeout must wait full duration, not 0 ticks */
    wfi_st.sem = &sem;
    wfi_st.wfi_calls = 0u;
    wfi_st.give_on_call = 0u;
    wfi_st.step_ms = 10u;
    wfi_st.all_masked = true;
    TEST_ASSERT(keel_osal_sem_take(&sem, 25u) == KEEL_ERR_TIMEOUT);
    TEST_ASSERT(wfi_st.wfi_calls == 3u);
    TEST_ASSERT(wfi_st.all_masked);
    TEST_ASSERT(!host_osal_is_irq_masked());

    host_osal_set_wfi_hook(NULL, NULL);
    host_time_set_fake_mode(false, 0u);
    TEST_ASSERT(host_time_init() == KEEL_OK);

#ifndef KEEL_SANITIZER_TSAN
    /* Verify keel_osal_mutex_unlock triggers KEEL_ASSERT on invalid handle */
    g_assert_hits = 0u;
    keel_assert_set_handler(test_assert_hook);
    if (setjmp(g_assert_jmp) == 0)
    {
        keel_osal_mutex_unlock(NULL);
        TEST_ASSERT(0);
    }
    TEST_ASSERT(g_assert_hits == 1u);
    keel_assert_set_handler(NULL);
#endif
}

#ifdef KEEL_USE_FREERTOS
#define TEST_CONC_ITERS 200u
#define TEST_CONC_STACK_WORDS 192u
#define TEST_RB_TOTAL_BYTES 1024u

static keel_osal_mutex_t g_conc_mtx;
static uint32_t g_conc_counter = 0u;
static keel_osal_sem_t g_conc_done_sem;
static keel_ringbuf_t g_conc_rb;
static uint8_t g_conc_rb_storage[32];
static uint32_t g_pre_sched_tick_ms = 0u;

static StaticTask_t g_conc_t1;
static StaticTask_t g_conc_t2;
static StaticTask_t g_conc_rb_prod;
static StaticTask_t g_conc_rb_cons;
static StaticTask_t g_conc_coord;
static StackType_t g_conc_stack1[TEST_CONC_STACK_WORDS];
static StackType_t g_conc_stack2[TEST_CONC_STACK_WORDS];
static StackType_t g_conc_stack_rb_prod[TEST_CONC_STACK_WORDS];
static StackType_t g_conc_stack_rb_cons[TEST_CONC_STACK_WORDS];
static StackType_t g_conc_stack_coord[TEST_CONC_STACK_WORDS];

static void test_conc_worker(void *arg)
{
    uint32_t prev_tick = keel_osal_get_tick_ms();

    KEEL_UNUSED(arg);
    TEST_ASSERT(prev_tick >= g_pre_sched_tick_ms);
    for (uint32_t i = 0u; i < TEST_CONC_ITERS; i++)
    {
        uint32_t cur_tick = keel_osal_get_tick_ms();

        TEST_ASSERT((int32_t)(cur_tick - prev_tick) >= 0);
        prev_tick = cur_tick;
        TEST_ASSERT(keel_osal_mutex_lock(&g_conc_mtx, 1000u) == KEEL_OK);
        g_conc_counter++;
        keel_osal_mutex_unlock(&g_conc_mtx);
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

static void test_conc_rb_producer(void *arg)
{
    size_t sent = 0u;

    KEEL_UNUSED(arg);
    while (sent < TEST_RB_TOTAL_BYTES)
    {
        uint8_t *wptr = NULL;
        size_t span = keel_ringbuf_write_span(&g_conc_rb, &wptr);
        if (span > 0u)
        {
            size_t rem = TEST_RB_TOTAL_BYTES - sent;
            size_t chunk = (span < rem) ? span : rem;
            if (chunk > 7u)
            {
                chunk = 7u;
            }
            for (size_t i = 0u; i < chunk; i++)
            {
                wptr[i] = (uint8_t)((sent + i) & 0xFFu);
            }
            keel_ringbuf_write_commit(&g_conc_rb, chunk);
            sent += chunk;
            TEST_ASSERT(keel_ringbuf_avail(&g_conc_rb) <= sizeof(g_conc_rb_storage));
            TEST_ASSERT(keel_ringbuf_free(&g_conc_rb) <= sizeof(g_conc_rb_storage));
        }
        else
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

static void test_conc_rb_consumer(void *arg)
{
    size_t recvd = 0u;

    KEEL_UNUSED(arg);
    while (recvd < TEST_RB_TOTAL_BYTES)
    {
        const uint8_t *rptr = NULL;
        size_t span = keel_ringbuf_read_span(&g_conc_rb, &rptr);
        if (span > 0u)
        {
            for (size_t i = 0u; i < span; i++)
            {
                TEST_ASSERT(rptr[i] == (uint8_t)((recvd + i) & 0xFFu));
            }
            keel_ringbuf_read_consume(&g_conc_rb, span);
            recvd += span;
        }
        else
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

static void test_conc_coordinator(void *arg)
{
    uint32_t post_sched_tick = keel_osal_get_tick_ms();
    uint32_t wake_ms = post_sched_tick;

    KEEL_UNUSED(arg);
    TEST_ASSERT(post_sched_tick >= g_pre_sched_tick_ms);

    /* Exercise post-scheduler keel_osal_delay_until() monotonic advancement */
    keel_osal_delay_until(&wake_ms, 5u);
    TEST_ASSERT((int32_t)(keel_osal_get_tick_ms() - post_sched_tick) >= 5);

    /* Exercise post-scheduler sem_give_from_isr() path */
    {
        keel_osal_sem_t isr_sem;
        TEST_ASSERT(keel_osal_sem_init(&isr_sem, 0u, 1u) == KEEL_OK);
        TEST_ASSERT(keel_osal_sem_give_from_isr(&isr_sem) == KEEL_OK);
        TEST_ASSERT(keel_osal_sem_take(&isr_sem, 100u) == KEEL_OK);
    }

    for (uint32_t i = 0u; i < 4u; i++)
    {
        TEST_ASSERT(keel_osal_sem_take(&g_conc_done_sem, 5000u) == KEEL_OK);
    }
    TEST_ASSERT(g_conc_counter == (TEST_CONC_ITERS * 2u));
    TEST_ASSERT(keel_ringbuf_avail(&g_conc_rb) == 0u);
    vTaskEndScheduler();
    for (;;)
    {
        keel_osal_delay_ms(100u);
    }
}

static void test_rtos_concurrency(void)
{
    g_conc_counter = 0u;
    TEST_ASSERT(keel_osal_mutex_init(&g_conc_mtx) == KEEL_OK);
    TEST_ASSERT(keel_osal_sem_init(&g_conc_done_sem, 0u, 4u) == KEEL_OK);
    TEST_ASSERT(keel_ringbuf_init(&g_conc_rb, g_conc_rb_storage, sizeof(g_conc_rb_storage)) ==
                KEEL_OK);

    keel_osal_delay_ms(5u);
    g_pre_sched_tick_ms = keel_osal_get_tick_ms();
    TEST_ASSERT(g_pre_sched_tick_ms >= 5u);

    TEST_ASSERT(xTaskCreateStatic(test_conc_worker, "w1", TEST_CONC_STACK_WORDS, NULL, 1u,
                                  g_conc_stack1, &g_conc_t1) != NULL);
    TEST_ASSERT(xTaskCreateStatic(test_conc_worker, "w2", TEST_CONC_STACK_WORDS, NULL, 1u,
                                  g_conc_stack2, &g_conc_t2) != NULL);
    TEST_ASSERT(xTaskCreateStatic(test_conc_rb_producer, "rbp", TEST_CONC_STACK_WORDS, NULL, 1u,
                                  g_conc_stack_rb_prod, &g_conc_rb_prod) != NULL);
    TEST_ASSERT(xTaskCreateStatic(test_conc_rb_consumer, "rbc", TEST_CONC_STACK_WORDS, NULL, 1u,
                                  g_conc_stack_rb_cons, &g_conc_rb_cons) != NULL);
    TEST_ASSERT(xTaskCreateStatic(test_conc_coordinator, "coord", TEST_CONC_STACK_WORDS, NULL, 2u,
                                  g_conc_stack_coord, &g_conc_coord) != NULL);
    vTaskStartScheduler();
}
#else
static void test_rtos_concurrency(void)
{
}
#endif

int main(void)
{
    test_assert_mechanism();
    test_err_str();
    test_fw_info_and_reset();
    test_boot_handoff_abi();
    test_log();
    test_ringbuf();
    test_time_and_osal_delay();
    test_osal_sync();
    test_rtos_concurrency();
    (void)printf("All keel core tests passed.\n");
    return 0;
}
