#ifndef CORE_FW_INFO_H
#define CORE_FW_INFO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define KEEL_FW_INFO_MAGIC 0x4B45454Cu /* "KEEL" */
#define KEEL_FW_INFO_ABI_MAJOR 1u
#define KEEL_FW_INFO_MIN_SIZE 24u
#define KEEL_FW_INFO_V1_SIZE 128u

/* Well-known firmware role IDs (products may define additional IDs >= 3u) */
#define KEEL_FW_ID_BOOT 1u
#define KEEL_FW_ID_APP 2u

/**
 * @brief Check whether a decoded firmware metadata record contains @p field.
 */
#define KEEL_FW_INFO_HAS_FIELD(info, field) \
    ((info)->struct_size >= (uint16_t)(offsetof(keel_fw_info_t, field) + sizeof((info)->field)))

/**
 * @brief Build-time read-only firmware metadata linked into the .fw_info section.
 *
 * Self-describing via abi_major + struct_size, 4-byte aligned with zero padding (128 bytes).
 * Future fields may ONLY be appended at the end; existing field offsets are immutable.
 */
typedef struct
{
    uint32_t magic;
    uint16_t abi_major;
    uint16_t struct_size;
    uint16_t fw_id;
    uint16_t hdr_reserved;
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
} keel_fw_info_t;

/**
 * @brief Return a pointer to the immutable firmware metadata record.
 */
const keel_fw_info_t *keel_fw_info_get(void);

/**
 * @brief Validate and decode a raw .fw_info buffer with forward/backward size handling.
 *
 * Rejects invalid magic, mismatched abi_major, unaligned or out-of-bounds struct_size,
 * zero-initializes missing trailing fields for shorter peers, and forces NUL termination
 * on all 6 fixed-length string fields.
 */
bool keel_fw_info_decode_raw(const uint8_t *buf, size_t buf_cap, keel_fw_info_t *out_info);

#ifdef __cplusplus
}
#endif

#endif /* CORE_FW_INFO_H */
