#include "core/fw_info.h"
#include "core/types.h"
#include "fw_meta_gen.h"

#if defined(__APPLE__)
#define FW_INFO_ATTR CORE_USED CORE_SECTION("__DATA,fw_info")
#else
#define FW_INFO_ATTR CORE_USED CORE_SECTION(".fw_info")
#endif

static const fw_info_t g_fw_info FW_INFO_ATTR = {
    .magic = FW_INFO_MAGIC,
    .struct_version = 1u,
    .board = FW_META_BOARD,
    .board_rev = FW_META_BOARD_REV,
    .git_hash = FW_META_GIT_HASH,
    .git_dirty = FW_META_GIT_DIRTY,
    .build_type = FW_META_BUILD_TYPE,
    .build_time = FW_META_BUILD_TIME,
};

const fw_info_t *fw_info_get(void)
{
    return &g_fw_info;
}
