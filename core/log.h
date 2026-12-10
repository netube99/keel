#ifndef CORE_LOG_H
#define CORE_LOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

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
typedef uint32_t (*keel_log_tick_fn_t)(void);
typedef bool (*keel_log_lock_fn_t)(void *ctx);
typedef void (*keel_log_unlock_fn_t)(void *ctx);

/**
 * @brief Configure the log output sink and optional monotonic timestamp source.
 * @note  Not thread-safe; call once during diagnostic channel initialization.
 */
void keel_log_init(keel_log_write_fn_t write_fn, const void *ctx, keel_log_tick_fn_t tick_fn);

/**
 * @brief Register optional serialization callbacks for multi-task RTOS logging.
 * @note  If @p lock_fn returns false (e.g., mutex timeout), the line is dropped.
 */
void keel_log_set_lock(keel_log_lock_fn_t lock_fn, keel_log_unlock_fn_t unlock_fn, void *ctx);

/**
 * @brief Switch logging into lockless panic mode for fatal/assert paths.
 *
 * Clears any registered lock callbacks to prevent deadlocks inside ISRs or
 * critical sections, optionally replaces the sink with a tick-ISR-free
 * emergency writer (pass NULL to keep current sink), and ensures ERROR logs
 * are not filtered out.
 */
void keel_log_enter_panic_mode(keel_log_write_fn_t emergency_sink, const void *ctx);

void keel_log_set_level(keel_log_level_t level);
keel_log_level_t keel_log_get_level(void);

#ifndef KEEL_LOG_COMPILE_LEVEL
#define KEEL_LOG_COMPILE_LEVEL KEEL_LOG_LEVEL_VAL_DEBUG
#endif

/**
 * @brief Format and emit a log line through the configured sink.
 * @note  Thread-safe when a lock callback is registered via @ref keel_log_set_lock.
 * @note  NOT ISR-safe unless in panic mode with an ISR-safe sink.
 */
void keel_log_printf(keel_log_level_t level, const char *tag, const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 3, 4)))
#endif
    ;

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
