#ifndef CORE_ERR_H
#define CORE_ERR_H

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Unified global error code type.
 *
 * All HAL, OSAL, driver, and application APIs return @ref keel_err_t.
 * `KEEL_OK` (0) indicates success; negative values indicate errors.
 */
typedef enum
{
    KEEL_OK = 0,
    KEEL_ERR_FAIL = -1,
    KEEL_ERR_INVALID_ARG = -2,
    KEEL_ERR_TIMEOUT = -3,
    KEEL_ERR_BUSY = -4,
    KEEL_ERR_NOT_SUPPORTED = -5,
    KEEL_ERR_NOT_INIT = -6,
    KEEL_ERR_NO_MEM = -7,
} keel_err_t;

/**
 * @brief Convert an @ref keel_err_t value to a human-readable static string.
 */
static inline const char *keel_err_str(keel_err_t err)
{
    switch (err)
    {
    case KEEL_OK:
        return "OK";
    case KEEL_ERR_FAIL:
        return "FAIL";
    case KEEL_ERR_INVALID_ARG:
        return "INVALID_ARG";
    case KEEL_ERR_TIMEOUT:
        return "TIMEOUT";
    case KEEL_ERR_BUSY:
        return "BUSY";
    case KEEL_ERR_NOT_SUPPORTED:
        return "NOT_SUPPORTED";
    case KEEL_ERR_NOT_INIT:
        return "NOT_INIT";
    case KEEL_ERR_NO_MEM:
        return "NO_MEM";
    default:
        return "UNKNOWN";
    }
}

#ifdef __cplusplus
}
#endif

#endif /* CORE_ERR_H */
