#include "core/log.h"
#include "core/port.h"
#include "core/types.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#if KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR

#ifndef KEEL_LOG_LINE_BUF_SIZE
#define KEEL_LOG_LINE_BUF_SIZE 128u
#endif

KEEL_STATIC_ASSERT(KEEL_LOG_LINE_BUF_SIZE >= 4u, "log line buffer must fit timestamp + CRLF");

typedef struct
{
    char *buf;
    size_t cap;
    size_t pos;
    bool truncated;
} log_buf_t;

/* Startup-configured sink; panic path publishes sink/level before releasing g_panic. */
static keel_log_write_fn_t g_write_fn = NULL;
static const void *g_write_ctx = NULL;
static keel_log_lock_fn_t g_lock_fn = NULL;
static keel_log_unlock_fn_t g_unlock_fn = NULL;
static void *g_lock_ctx = NULL;
static int g_level = (int)KEEL_LOG_LEVEL_INFO;
static bool g_panic = false;

static void log_putc(log_buf_t *out, char ch)
{
    if (out->pos < out->cap)
    {
        out->buf[out->pos] = ch;
        out->pos++;
    }
    else
    {
        out->truncated = true;
    }
}

static void log_puts(log_buf_t *out, const char *str)
{
    const char *p = (str != NULL) ? str : "(null)";

    while ((*p != '\0') && (!out->truncated))
    {
        log_putc(out, *p);
        p++;
    }
}

static void log_pad(log_buf_t *out, char ch, size_t count)
{
    for (size_t i = 0u; (i < count) && (!out->truncated); i++)
    {
        log_putc(out, ch);
    }
}

static void log_put_num(log_buf_t *out, unsigned long val, unsigned int base, bool upper,
                        size_t width, bool zero_pad, char sign_ch)
{
    char digits[24];
    const char *hex = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    size_t len = 0u;

    for (; (len < (sizeof(digits) - 1u)) && ((val > 0ul) || (len == 0u)); len++)
    {
        unsigned long d = (base == 16u) ? (val & 15ul) : (val % 10ul);
        digits[len] = ((base == 16u) && (d >= 10ul)) ? hex[d] : (char)('0' + (int)d);
        val = (base == 16u) ? (val >> 4u) : (val / 10ul);
    }

    size_t total = len + ((sign_ch != '\0') ? 1u : 0u);
    size_t pad = (width > total) ? (width - total) : 0u;

    if ((sign_ch != '\0') && zero_pad)
    {
        log_putc(out, sign_ch);
    }
    if (!zero_pad)
    {
        log_pad(out, ' ', pad);
        if (sign_ch != '\0')
        {
            log_putc(out, sign_ch);
        }
    }
    else
    {
        log_pad(out, '0', pad);
    }
    while ((len > 0u) && (!out->truncated))
    {
        len--;
        log_putc(out, digits[len]);
    }
}

static void log_vformat(log_buf_t *out, const char *fmt, va_list *args)
{
    const char *p = (fmt != NULL) ? fmt : "";

    while ((*p != '\0') && (!out->truncated))
    {
        bool zero_pad = false;
        bool is_long = false;
        size_t width = 0u;

        if (*p != '%')
        {
            log_putc(out, *p);
            p++;
            continue;
        }
        p++;
        if (*p == '%')
        {
            log_putc(out, '%');
            p++;
            continue;
        }
        if (*p == '0')
        {
            zero_pad = true;
            p++;
        }
        while ((*p >= '0') && (*p <= '9'))
        {
            width = (width * 10u) + (size_t)(*p - '0');
            width = (width > 255u) ? 255u : width;
            p++;
        }
        if (*p == 'l')
        {
            is_long = true;
            p++;
        }
        if (is_long && ((*p == 's') || (*p == 'c')))
        {
            log_putc(out, '%');
            log_putc(out, 'l');
            log_putc(out, *p);
            return;
        }
        switch (*p)
        {
        case 'd':
        case 'i':
        {
            long sval = is_long ? va_arg(*args, long) : (long)va_arg(*args, int);
            unsigned long mag = (sval < 0L) ? (0ul - (unsigned long)sval) : (unsigned long)sval;
            log_put_num(out, mag, 10u, false, width, zero_pad, (sval < 0L) ? '-' : '\0');
            break;
        }
        case 'u':
        case 'x':
        case 'X':
        {
            unsigned long uval =
                is_long ? va_arg(*args, unsigned long) : (unsigned long)va_arg(*args, unsigned int);
            log_put_num(out, uval, (*p == 'u') ? 10u : 16u, (*p == 'X'), width, zero_pad, '\0');
            break;
        }
        case 's':
            log_puts(out, va_arg(*args, const char *));
            break;
        case 'c':
            log_putc(out, (char)va_arg(*args, int));
            break;
        case 'p':
            log_puts(out, "0x");
            log_put_num(out, (unsigned long)(uintptr_t)va_arg(*args, void *), 16u, false,
                        sizeof(void *) * 2u, true, '\0');
            break;
        case '\0':
            return;
        default:
            log_putc(out, '%');
            log_putc(out, *p);
            return;
        }
        p++;
    }
}

void keel_log_init(keel_log_write_fn_t write_fn, const void *ctx)
{
    g_write_ctx = ctx;
    g_write_fn = write_fn;
    KEEL_ATOMIC_STORE_REL(&g_panic, false);
}

void keel_log_set_lock(keel_log_lock_fn_t lock_fn, keel_log_unlock_fn_t unlock_fn, void *ctx)
{
    g_unlock_fn = unlock_fn;
    g_lock_ctx = ctx;
    g_lock_fn = lock_fn;
}

void keel_log_enter_panic_mode(keel_log_write_fn_t sink, const void *ctx)
{
    if (sink != NULL)
    {
        g_write_ctx = ctx;
        g_write_fn = sink;
    }
    if (KEEL_ATOMIC_LOAD_RELAXED(&g_level) < (int)KEEL_LOG_LEVEL_ERROR)
    {
        KEEL_ATOMIC_STORE_RELAXED(&g_level, (int)KEEL_LOG_LEVEL_ERROR);
    }
    KEEL_ATOMIC_STORE_REL(&g_panic, true);
}

void keel_log_set_level(keel_log_level_t level)
{
    KEEL_ATOMIC_STORE_RELAXED(&g_level, (int)level);
}

keel_log_level_t keel_log_get_level(void)
{
    return (keel_log_level_t)KEEL_ATOMIC_LOAD_RELAXED(&g_level);
}

void keel_log_printf(keel_log_level_t level, const char *tag, const char *fmt, ...)
{
    char buf[KEEL_LOG_LINE_BUF_SIZE];
    log_buf_t out = {.buf = buf, .cap = KEEL_LOG_LINE_BUF_SIZE - 2u, .pos = 0u, .truncated = false};
    va_list args;
    bool panic = KEEL_ATOMIC_LOAD_ACQ(&g_panic);
    keel_log_write_fn_t write_fn = g_write_fn;
    const void *write_ctx = g_write_ctx;
    keel_log_lock_fn_t lock_fn = panic ? NULL : g_lock_fn;
    keel_log_unlock_fn_t unlock_fn = panic ? NULL : g_unlock_fn;
    void *lock_ctx = panic ? NULL : g_lock_ctx;
    int cur_level = KEEL_ATOMIC_LOAD_RELAXED(&g_level);
    char level_ch = '?';

    if ((write_fn == NULL) || (level < KEEL_LOG_LEVEL_ERROR) || ((int)level > cur_level))
    {
        return;
    }
    if ((level >= KEEL_LOG_LEVEL_ERROR) && (level <= KEEL_LOG_LEVEL_DEBUG))
    {
        const char level_names[] = {'?', 'E', 'W', 'I', 'D'};
        level_ch = level_names[(int)level + 1];
    }
    log_putc(&out, '[');
    log_put_num(&out, panic ? 0ul : (unsigned long)keel_tick_ms(), 10u, false, 6u, true, '\0');
    log_puts(&out, "][");
    log_putc(&out, level_ch);
    log_puts(&out, "][");
    log_puts(&out, (tag != NULL) ? tag : "-");
    log_puts(&out, "] ");
    va_start(args, fmt);
    log_vformat(&out, fmt, &args);
    va_end(args);
    if (out.truncated && (out.cap > 0u))
    {
        out.buf[out.cap - 1u] = '~';
    }
    buf[out.pos] = '\r';
    buf[out.pos + 1u] = '\n';
    out.pos += 2u;
    if (lock_fn != NULL)
    {
        if (!lock_fn(lock_ctx))
        {
            return;
        }
        write_fn(buf, out.pos, write_ctx);
        if (unlock_fn != NULL)
        {
            unlock_fn(lock_ctx);
        }
    }
    else
    {
        write_fn(buf, out.pos, write_ctx);
    }
}

#endif /* KEEL_LOG_COMPILE_LEVEL >= KEEL_LOG_LEVEL_VAL_ERROR */
