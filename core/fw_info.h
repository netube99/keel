#ifndef CORE_FW_INFO_H
#define CORE_FW_INFO_H
#include "core/types.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
#define KEEL_FW_INFO_MAGIC 0x4C45454Bu /* raw bytes "KEEL" (little-endian storage) */
#define KEEL_FW_INFO_SIZE 64u
/* Frozen 64 B little-endian identity card in .fw_info: zero padding, no build timestamp.
 * Do not grow/reorder or reuse reserved; product/OTA metadata belongs in a signed image header. */
typedef struct
{
    uint32_t magic;
    uint16_t ver_major;
    uint16_t ver_minor;
    uint16_t ver_patch;
    uint8_t git_dirty;
    uint8_t reserved;
    char target[16];
    char board[16];
    char git_hash[12];
    char build_type[8];
} keel_fw_info_t;
const keel_fw_info_t *keel_fw_info_get(void);
#ifdef __cplusplus
}
#endif
#endif /* CORE_FW_INFO_H */
