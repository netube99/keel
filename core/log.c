#include "core/log.h"

#include <stdarg.h>
#include <stdbool.h>

#ifndef LOG_LINE_BUF_SIZE
#define LOG_LINE_BUF_SIZE 192u
#endif

typedef struct
{
    char *buf;
    size_t cap;
    size_t pos;
    bool truncated;
} log_buf_t;

static log_write_fn_t g_write_fn = NULL;
static const void *g_write_ctx = NULL;
static log_tick_fn_t g_tick_fn = NULL;
static log_level_t g_log_level = LOG_LEVEL_INFO;

static char level_char(log_level_t level)
{
    switch (level)
    {
    case LOG_LEVEL_ERROR:
        return 'E';
    case LOG_LEVEL_WARN:
        return 'W';
    case LOG_LEVEL_INFO:
        return 'I';
    case LOG_LEVEL_DEBUG:
        return 'D';
    default:
        return '?';
    }
}

static void buf_putc(log_buf_t *out, char ch)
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

static void buf_puts(log_buf_t *out, const char *str)
{
    const char *p = (str != NULL) ? str : "(null)";
    while (*p != '\0')
    {
        buf_putc(out, *p);
        p++;
    }
}

static void buf_put_uint(log_buf_t *out, unsigned long val, unsigned int base,
                         bool upper, size_t min_width, char pad_char,
                         char sign_ch)
{
    char digits[24];
    size_t len = 0u;
    const char *hex = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    size_t total = 0u;

    if (val == 0ul)
    {
        digits[len++] = '0';
    }
    else
    {
        while ((val > 0ul) && (len < sizeof(digits)))
        {
            digits[len++] = hex[val % base];
            val /= base;
        }
    }

    total = len + ((sign_ch != '\0') ? 1u : 0u);
    if ((sign_ch != '\0') && (pad_char == '0'))
    {
        buf_putc(out, sign_ch);
    }
    while (total < min_width)
    {
        buf_putc(out, pad_char);
        total++;
    }
    if ((sign_ch != '\0') && (pad_char != '0'))
    {
        buf_putc(out, sign_ch);
    }
    while (len > 0u)
    {
        len--;
        buf_putc(out, digits[len]);
    }
}

static void buf_put_signed(log_buf_t *out, long val, size_t min_width,
                           char pad_char)
{
    unsigned long uval = 0ul;
    char sign_ch = '\0';

    if (val < 0L)
    {
        sign_ch = '-';
        uval = (unsigned long)(-(val + 1L)) + 1uL;
    }
    else
    {
        uval = (unsigned long)val;
    }
    buf_put_uint(out, uval, 10u, false, min_width, pad_char, sign_ch);
}

static void log_vformat(log_buf_t *out, const char *fmt, va_list args)
{
    const char *p = (fmt != NULL) ? fmt : "";

    while (*p != '\0')
    {
        char pad_char = ' ';
        size_t width = 0u;
        bool is_long = false;

        if (*p != '%')
        {
            buf_putc(out, *p);
            p++;
            continue;
        }
        p++;
        if (*p == '0')
        {
            pad_char = '0';
            p++;
        }
        while ((*p >= '0') && (*p <= '9'))
        {
            width = (width * 10u) + (size_t)(*p - '0');
            p++;
        }
        if (*p == 'l')
        {
            is_long = true;
            p++;
        }

        switch (*p)
        {
        case '\0':
            return;
        case '%':
            buf_putc(out, '%');
            break;
        case 'c':
            buf_putc(out, (char)va_arg(args, int));
            break;
        case 's':
            buf_puts(out, va_arg(args, const char *));
            break;
        case 'd':
        case 'i':
            buf_put_signed(
                out, is_long ? va_arg(args, long) : (long)va_arg(args, int),
                width, pad_char);
            break;
        case 'u':
            buf_put_uint(out,
                         is_long ? va_arg(args, unsigned long)
                                 : (unsigned long)va_arg(args, unsigned int),
                         10u, false, width, pad_char, '\0');
            break;
        case 'x':
        case 'X':
            buf_put_uint(out,
                         is_long ? va_arg(args, unsigned long)
                                 : (unsigned long)va_arg(args, unsigned int),
                         16u, (*p == 'X'), width, pad_char, '\0');
            break;
        case 'p':
            buf_puts(out, "0x");
            buf_put_uint(out, (unsigned long)(uintptr_t)va_arg(args, void *),
                         16u, false, sizeof(uintptr_t) * 2u, '0', '\0');
            break;
        default:
            buf_putc(out, '%');
            buf_putc(out, *p);
            break;
        }
        p++;
    }
}

void log_init(log_write_fn_t write_fn, const void *ctx, log_tick_fn_t tick_fn)
{
    g_write_fn = write_fn;
    g_write_ctx = ctx;
    g_tick_fn = tick_fn;
}

void log_set_level(log_level_t level)
{
    g_log_level = level;
}

log_level_t log_get_level(void)
{
    return g_log_level;
}

void log_printf(log_level_t level, const char *tag, const char *fmt, ...)
{
    char buf[LOG_LINE_BUF_SIZE];
    log_buf_t out = {
        .buf = buf,
        .cap = LOG_LINE_BUF_SIZE - 2u,
        .pos = 0u,
        .truncated = false,
    };
    uint32_t tick = 0u;
    va_list args;

    if ((g_write_fn == NULL) || (level > g_log_level))
    {
        return;
    }

    if (g_tick_fn != NULL)
    {
        tick = g_tick_fn();
    }

    buf_putc(&out, '[');
    buf_put_uint(&out, (unsigned long)tick, 10u, false, 6u, ' ', '\0');
    buf_puts(&out, "][");
    buf_putc(&out, level_char(level));
    buf_puts(&out, "][");
    buf_puts(&out, (tag != NULL) ? tag : "-");
    buf_puts(&out, "] ");

    va_start(args, fmt);
    log_vformat(&out, fmt, args);
    va_end(args);

    if (out.truncated && (out.cap > 0u))
    {
        out.buf[out.cap - 1u] = '~';
    }

    buf[out.pos++] = '\r';
    buf[out.pos++] = '\n';
    g_write_fn(buf, out.pos, g_write_ctx);
}
