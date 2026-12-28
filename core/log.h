#ifndef CORE_LOG_H
#define CORE_LOG_H
#include "core/types.h"
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C"
{
#endif
#define KEEL_LOG_LEVEL_VAL_NONE (-1)
#define KEEL_LOG_LEVEL_VAL_ERROR 0
#define KEEL_LOG_LEVEL_VAL_WARN 1
#define KEEL_LOG_LEVEL_VAL_INFO 2
#define KEEL_LOG_LEVEL_VAL_DEBUG 3
typedef enum
{
    KEEL_LOG_LEVEL_NONE = KEEL_LOG_LEVEL_VAL_NONE,
    KEEL_LOG_LEVEL_ERROR = KEEL_LOG_LEVEL_VAL_ERROR,
    KEEL_LOG_LEVEL_WARN = KEEL_LOG_LEVEL_VAL_WARN,
    KEEL_LOG_LEVEL_INFO = KEEL_LOG_LEVEL_VAL_INFO,
    KEEL_LOG_LEVEL_DEBUG = KEEL_LOG_LEVEL_VAL_DEBUG,
} keel_log_level_t;
typedef void (*keel_log_write_fn_t)(const char *data, size_t len, const void *ctx);
typedef bool (*keel_log_lock_fn_t)(void *ctx);
typedef void (*keel_log_unlock_fn_t)(void *ctx);
#ifndef KEEL_LOG_COMPILE_LEVEL
#define KEEL_LOG_COMPILE_LEVEL KEEL_LOG_LEVEL_VAL_DEBUG
#endif
#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR
/** Configure sink (startup, single-threaded); timestamps come from keel_tick_ms(). */
void keel_log_init(keel_log_write_fn_t write_fn, const void *ctx);
/** Multi-task serialization hooks (startup, single-threaded); false lock return drops the line.
 *  Register only after any pre-scheduler log output when callbacks invoke blocking RTOS
 *  primitives. */
void keel_log_set_lock(keel_log_lock_fn_t lock_fn, keel_log_unlock_fn_t unlock_fn, void *ctx);
/** Lockless panic mode (single-core, IRQs masked): sets optional sink, releases panic flag,
 *  and skips keel_tick_ms() so above-syscall ISRs never re-enter RTOS priority assertions. */
void keel_log_enter_panic_mode(keel_log_write_fn_t sink, const void *ctx);
void keel_log_set_level(keel_log_level_t level);
keel_log_level_t keel_log_get_level(void);
/**
 * Supported subset: `%d %i %u %x %X %s %c %p %%`; optional `0` flag/width apply to integers
 * (`%s/%c/%p` ignore width), and `l` applies to integer conversions only.
 * Unsupported specifiers print literally and stop parsing to protect va_list.
 * Callers are still format-checked by the compiler against full printf syntax.
 */
void keel_log_printf(keel_log_level_t level, const char *tag, const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 3, 4)))
#endif
    ;
#else
static inline void keel_log_init(keel_log_write_fn_t write_fn, const void *ctx)
{
    (void)write_fn;
    (void)ctx;
}
static inline void keel_log_set_lock(keel_log_lock_fn_t lock_fn, keel_log_unlock_fn_t unlock_fn,
                                     void *ctx)
{
    (void)lock_fn;
    (void)unlock_fn;
    (void)ctx;
}
static inline void keel_log_enter_panic_mode(keel_log_write_fn_t sink, const void *ctx)
{
    (void)sink;
    (void)ctx;
}
static inline void keel_log_set_level(keel_log_level_t level)
{
    (void)level;
}
static inline keel_log_level_t keel_log_get_level(void)
{
    return KEEL_LOG_LEVEL_NONE;
}
#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 3, 4)))
#endif
static inline void keel_log_printf(keel_log_level_t level, const char *tag, const char *fmt, ...)
{
    (void)level;
    (void)tag;
    (void)fmt;
}
#endif
#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR
#define KEEL_LOG_E(tag, ...) keel_log_printf(KEEL_LOG_LEVEL_ERROR, (tag), __VA_ARGS__)
#else
#define KEEL_LOG_E(tag, ...) ((void)0)
#endif
#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_WARN
#define KEEL_LOG_W(tag, ...) keel_log_printf(KEEL_LOG_LEVEL_WARN, (tag), __VA_ARGS__)
#else
#define KEEL_LOG_W(tag, ...) ((void)0)
#endif
#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_INFO
#define KEEL_LOG_I(tag, ...) keel_log_printf(KEEL_LOG_LEVEL_INFO, (tag), __VA_ARGS__)
#else
#define KEEL_LOG_I(tag, ...) ((void)0)
#endif
#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_DEBUG
#define KEEL_LOG_D(tag, ...) keel_log_printf(KEEL_LOG_LEVEL_DEBUG, (tag), __VA_ARGS__)
#else
#define KEEL_LOG_D(tag, ...) ((void)0)
#endif
#ifdef __cplusplus
}
#endif
#endif /* CORE_LOG_H */
