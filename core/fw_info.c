#include "core/fw_info.h"
#include "core/types.h"
#include "fw_meta_gen.h"
#include <stddef.h>

#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
    (__BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__)
#error "keel_fw_info_t ABI requires little-endian byte order"
#endif
KEEL_STATIC_ASSERT(sizeof(keel_fw_info_t) == KEEL_FW_INFO_SIZE,
                   "keel_fw_info_t must remain exactly 64 bytes");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, magic) == 0u, "magic offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, ver_major) == 4u, "ver_major offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, ver_minor) == 6u, "ver_minor offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, ver_patch) == 8u, "ver_patch offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, git_dirty) == 10u, "git_dirty offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, reserved) == 11u, "reserved offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, target) == 12u, "target offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, board) == 28u, "board offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, git_hash) == 44u, "git_hash offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, build_type) == 56u, "build_type offset drifted");
KEEL_STATIC_ASSERT(FW_META_VER_MAJOR <= UINT16_MAX, "FW_META_VER_MAJOR must fit uint16_t");
KEEL_STATIC_ASSERT(FW_META_VER_MINOR <= UINT16_MAX, "FW_META_VER_MINOR must fit uint16_t");
KEEL_STATIC_ASSERT(FW_META_VER_PATCH <= UINT16_MAX, "FW_META_VER_PATCH must fit uint16_t");
KEEL_STATIC_ASSERT(FW_META_GIT_DIRTY <= 1u, "FW_META_GIT_DIRTY must be 0 or 1");
KEEL_STATIC_ASSERT(sizeof(FW_META_TARGET) <= sizeof(((keel_fw_info_t *)0)->target),
                   "FW_META_TARGET must fit with NUL terminator");
KEEL_STATIC_ASSERT(sizeof(FW_META_BOARD) <= sizeof(((keel_fw_info_t *)0)->board),
                   "FW_META_BOARD must fit with NUL terminator");
KEEL_STATIC_ASSERT(sizeof(FW_META_GIT_HASH) <= sizeof(((keel_fw_info_t *)0)->git_hash),
                   "FW_META_GIT_HASH must fit with NUL terminator");
KEEL_STATIC_ASSERT(sizeof(FW_META_BUILD_TYPE) <= sizeof(((keel_fw_info_t *)0)->build_type),
                   "FW_META_BUILD_TYPE must fit with NUL terminator");
static const keel_fw_info_t g_fw_info KEEL_USED KEEL_ALIGNED(4) KEEL_SECTION(".fw_info") = {
    .magic = KEEL_FW_INFO_MAGIC,
    .ver_major = FW_META_VER_MAJOR,
    .ver_minor = FW_META_VER_MINOR,
    .ver_patch = FW_META_VER_PATCH,
    .git_dirty = FW_META_GIT_DIRTY,
    .reserved = 0u,
    .target = FW_META_TARGET,
    .board = FW_META_BOARD,
    .git_hash = FW_META_GIT_HASH,
    .build_type = FW_META_BUILD_TYPE,
};
const keel_fw_info_t *keel_fw_info_get(void)
{
    return &g_fw_info;
}
