#ifndef CORE_FW_INFO_H
#define CORE_FW_INFO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define FW_INFO_MAGIC 0x4B45454Cu /* "KEEL" */

/**
 * @brief Build-time injected firmware metadata linked into a fixed section (.fw_info).
 */
typedef struct
{
    uint32_t magic;
    uint32_t struct_version;
    char board[32];
    char board_rev[16];
    char git_hash[16];
    uint8_t git_dirty;
    char build_type[16];
    char build_time[32];
} fw_info_t;

/**
 * @brief Return a pointer to the immutable firmware metadata record.
 */
const fw_info_t *fw_info_get(void);

#ifdef __cplusplus
}
#endif

#endif /* CORE_FW_INFO_H */
