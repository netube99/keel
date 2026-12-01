#ifndef CORE_ERR_H
#define CORE_ERR_H

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Unified global error code type.
 *
 * All HAL, OSAL, driver, and application APIs return @ref err_t.
 * `ERR_OK` (0) indicates success; negative values indicate errors.
 */
typedef enum
{
    ERR_OK = 0,
    ERR_FAIL = -1,
    ERR_INVALID_ARG = -2,
    ERR_TIMEOUT = -3,
    ERR_BUSY = -4,
    ERR_NOT_SUPPORTED = -5,
    ERR_NOT_INIT = -6,
    ERR_NO_MEM = -7,
} err_t;

/**
 * @brief Convert an @ref err_t value to a human-readable static string.
 */
static inline const char *err_str(err_t err)
{
    switch (err)
    {
    case ERR_OK:
        return "OK";
    case ERR_FAIL:
        return "FAIL";
    case ERR_INVALID_ARG:
        return "INVALID_ARG";
    case ERR_TIMEOUT:
        return "TIMEOUT";
    case ERR_BUSY:
        return "BUSY";
    case ERR_NOT_SUPPORTED:
        return "NOT_SUPPORTED";
    case ERR_NOT_INIT:
        return "NOT_INIT";
    case ERR_NO_MEM:
        return "NO_MEM";
    default:
        return "UNKNOWN";
    }
}

#ifdef __cplusplus
}
#endif

#endif /* CORE_ERR_H */
