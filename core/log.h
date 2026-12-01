#ifndef CORE_LOG_H
#define CORE_LOG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define LOG_LEVEL_VAL_ERROR 0
#define LOG_LEVEL_VAL_WARN 1
#define LOG_LEVEL_VAL_INFO 2
#define LOG_LEVEL_VAL_DEBUG 3

typedef enum
{
    LOG_LEVEL_ERROR = LOG_LEVEL_VAL_ERROR,
    LOG_LEVEL_WARN = LOG_LEVEL_VAL_WARN,
    LOG_LEVEL_INFO = LOG_LEVEL_VAL_INFO,
    LOG_LEVEL_DEBUG = LOG_LEVEL_VAL_DEBUG,
} log_level_t;

typedef void (*log_write_fn_t)(const char *data, size_t len, const void *ctx);
typedef uint32_t (*log_tick_fn_t)(void);

/**
 * @brief Configure the log output sink and optional monotonic timestamp source.
 * @note  Not thread-safe; call once during Stage 2 initialization.
 */
void log_init(log_write_fn_t write_fn, const void *ctx, log_tick_fn_t tick_fn);

void log_set_level(log_level_t level);
log_level_t log_get_level(void);

#ifndef LOG_COMPILE_LEVEL
#define LOG_COMPILE_LEVEL LOG_LEVEL_VAL_DEBUG
#endif

/**
 * @brief Format and emit a log line through the configured sink.
 * @note  Not thread-safe or ISR-safe; invokes the synchronous write sink.
 */
void log_printf(log_level_t level, const char *tag, const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 3, 4)))
#endif
    ;

#if LOG_COMPILE_LEVEL >= LOG_LEVEL_VAL_ERROR
#define LOG_E(tag, fmt, ...) \
    log_printf(LOG_LEVEL_ERROR, tag, fmt, ##__VA_ARGS__)
#else
#define LOG_E(tag, fmt, ...) ((void)0)
#endif

#if LOG_COMPILE_LEVEL >= LOG_LEVEL_VAL_WARN
#define LOG_W(tag, fmt, ...) log_printf(LOG_LEVEL_WARN, tag, fmt, ##__VA_ARGS__)
#else
#define LOG_W(tag, fmt, ...) ((void)0)
#endif

#if LOG_COMPILE_LEVEL >= LOG_LEVEL_VAL_INFO
#define LOG_I(tag, fmt, ...) log_printf(LOG_LEVEL_INFO, tag, fmt, ##__VA_ARGS__)
#else
#define LOG_I(tag, fmt, ...) ((void)0)
#endif

#if LOG_COMPILE_LEVEL >= LOG_LEVEL_VAL_DEBUG
#define LOG_D(tag, fmt, ...) \
    log_printf(LOG_LEVEL_DEBUG, tag, fmt, ##__VA_ARGS__)
#else
#define LOG_D(tag, fmt, ...) ((void)0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* CORE_LOG_H */
