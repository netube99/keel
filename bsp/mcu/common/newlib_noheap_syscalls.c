#include "bsp/keel_bsp.h"
#include "core/types.h"

#include <errno.h>
#include <sys/stat.h>

/* Reason: fixed newlib-nano no-heap syscall ABI stubs for embedded targets */
/* NOLINTBEGIN(readability-identifier-naming) */
void _exit(int status);
int _close(int fd);
int _fstat(int fd, struct stat *st);
int _getpid(void);
int _isatty(int fd);
int _kill(int pid, int sig);
int _lseek(int fd, int ptr, int dir);
int _read(int fd, char *ptr, int len);
void *_sbrk(int incr);
int _write(int fd, char *ptr, int len);
/* NOLINTEND(readability-identifier-naming) */

/* NOLINTNEXTLINE(readability-identifier-naming) */
void _exit(int status)
{
    KEEL_UNUSED(status);
    keel_bsp_fatal(KEEL_ERR_FAIL);
}

/* NOLINTNEXTLINE(readability-identifier-naming) */
int _close(int fd)
{
    KEEL_UNUSED(fd);
    return -1;
}

/* NOLINTNEXTLINE(readability-identifier-naming) */
int _fstat(int fd, struct stat *st)
{
    KEEL_UNUSED(fd);
    if (st != NULL)
    {
        st->st_mode = S_IFCHR;
    }
    return 0;
}

/* NOLINTNEXTLINE(readability-identifier-naming) */
int _getpid(void)
{
    return 1;
}

/* NOLINTNEXTLINE(readability-identifier-naming) */
int _isatty(int fd)
{
    KEEL_UNUSED(fd);
    return 1;
}

/* NOLINTNEXTLINE(readability-identifier-naming) */
int _kill(int pid, int sig)
{
    KEEL_UNUSED(pid);
    KEEL_UNUSED(sig);
    errno = EINVAL;
    return -1;
}

/* NOLINTNEXTLINE(readability-identifier-naming) */
int _lseek(int fd, int ptr, int dir)
{
    KEEL_UNUSED(fd);
    KEEL_UNUSED(ptr);
    KEEL_UNUSED(dir);
    return 0;
}

/* NOLINTNEXTLINE(readability-identifier-naming) */
int _read(int fd, char *ptr, int len)
{
    KEEL_UNUSED(fd);
    KEEL_UNUSED(ptr);
    KEEL_UNUSED(len);
    return 0;
}

/* NOLINTNEXTLINE(readability-identifier-naming) */
void *_sbrk(int incr)
{
    KEEL_UNUSED(incr);
    keel_bsp_fatal(KEEL_ERR_NO_MEM);
}

/* NOLINTNEXTLINE(readability-identifier-naming) */
int _write(int fd, char *ptr, int len)
{
    KEEL_UNUSED(fd);
    KEEL_UNUSED(ptr);
    return len;
}
