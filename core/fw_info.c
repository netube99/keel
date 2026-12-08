#include "core/fw_info.h"
#include "core/assert.h"
#include "core/types.h"
#include "fw_meta_gen.h"

CORE_STATIC_ASSERT(sizeof(fw_info_t) == 128u,
                   "fw_info_t size must remain 128 bytes with zero padding");
CORE_STATIC_ASSERT(offsetof(fw_info_t, magic) == 0u, "fw_info_t.magic offset drifted");
CORE_STATIC_ASSERT(offsetof(fw_info_t, fw_id) == 8u, "fw_info_t.fw_id offset drifted");
CORE_STATIC_ASSERT(offsetof(fw_info_t, image_origin) == 12u,
                   "fw_info_t.image_origin offset drifted");
CORE_STATIC_ASSERT(offsetof(fw_info_t, target) == 24u, "fw_info_t.target offset drifted");

#if defined(__APPLE__)
#define FW_INFO_ATTR CORE_USED CORE_SECTION("__DATA,fw_info")
#else
#define FW_INFO_ATTR CORE_USED CORE_SECTION(".fw_info")
#endif

static const fw_info_t g_fw_info FW_INFO_ATTR = {
    .magic = FW_INFO_MAGIC,
    .struct_version = FW_INFO_STRUCT_VERSION,
    .struct_size = (uint16_t)sizeof(fw_info_t),
    .fw_id = FW_META_FW_ID,
    .abi_major = FW_INFO_ABI_MAJOR,
    .abi_minor = FW_INFO_ABI_MINOR,
    .image_origin = FW_META_IMAGE_ORIGIN,
    .ver_major = FW_META_VER_MAJOR,
    .ver_minor = FW_META_VER_MINOR,
    .ver_patch = FW_META_VER_PATCH,
    .git_dirty = FW_META_GIT_DIRTY,
    .reserved = 0u,
    .target = FW_META_TARGET,
    .board = FW_META_BOARD,
    .board_rev = FW_META_BOARD_REV,
    .git_hash = FW_META_GIT_HASH,
    .build_type = FW_META_BUILD_TYPE,
    .build_time = FW_META_BUILD_TIME,
};

const fw_info_t *fw_info_get(void)
{
    return &g_fw_info;
}
