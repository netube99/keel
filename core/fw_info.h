#ifndef CORE_FW_INFO_H
#define CORE_FW_INFO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define FW_INFO_MAGIC 0x4B45454Cu /* "KEEL" */
#define FW_INFO_STRUCT_VERSION 4u
#define FW_INFO_ABI_MAJOR 1u
#define FW_INFO_ABI_MINOR 0u

/* Well-known firmware role IDs (products may define additional IDs >= 4u) */
#define FW_ID_BOOT 1u
#define FW_ID_APP 2u

/**
 * @brief Build-time read-only firmware metadata linked into the .fw_info section.
 *
 * Explicitly 4-byte aligned with zero implicit padding (128 bytes).
 */
typedef struct
{
    uint32_t magic;
    uint16_t struct_version;
    uint16_t struct_size;
    uint16_t fw_id;
    uint8_t abi_major;
    uint8_t abi_minor;
    uint32_t image_origin;
    uint16_t ver_major;
    uint16_t ver_minor;
    uint16_t ver_patch;
    uint8_t git_dirty;
    uint8_t reserved;
    char target[16];
    char board[24];
    char board_rev[12];
    char git_hash[12];
    char build_type[16];
    char build_time[24];
} fw_info_t;

/**
 * @brief Return a pointer to the immutable firmware metadata record.
 */
const fw_info_t *fw_info_get(void);

#ifdef __cplusplus
}
#endif

#endif /* CORE_FW_INFO_H */
