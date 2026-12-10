#include "core/fw_info.h"
#include "core/types.h"
#include "fw_meta_gen.h"

#include <string.h>

KEEL_STATIC_ASSERT(sizeof(keel_fw_info_t) == KEEL_FW_INFO_V1_SIZE,
                   "keel_fw_info_t size must remain 128 bytes with zero padding");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, magic) == 0u, "keel_fw_info_t.magic offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, abi_major) == 4u,
                   "keel_fw_info_t.abi_major offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, struct_size) == 6u,
                   "keel_fw_info_t.struct_size offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, fw_id) == 8u, "keel_fw_info_t.fw_id offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, image_origin) == 12u,
                   "keel_fw_info_t.image_origin offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_fw_info_t, target) == KEEL_FW_INFO_MIN_SIZE,
                   "keel_fw_info_t.target offset drifted");
KEEL_STATIC_ASSERT(sizeof(FW_META_TARGET) <= sizeof(((keel_fw_info_t *)0)->target),
                   "FW_META_TARGET must leave room for NUL terminator");
KEEL_STATIC_ASSERT(sizeof(FW_META_BOARD) <= sizeof(((keel_fw_info_t *)0)->board),
                   "FW_META_BOARD must leave room for NUL terminator");
KEEL_STATIC_ASSERT(sizeof(FW_META_BOARD_REV) <= sizeof(((keel_fw_info_t *)0)->board_rev),
                   "FW_META_BOARD_REV must leave room for NUL terminator");
KEEL_STATIC_ASSERT(sizeof(FW_META_GIT_HASH) <= sizeof(((keel_fw_info_t *)0)->git_hash),
                   "FW_META_GIT_HASH must leave room for NUL terminator");
KEEL_STATIC_ASSERT(sizeof(FW_META_BUILD_TYPE) <= sizeof(((keel_fw_info_t *)0)->build_type),
                   "FW_META_BUILD_TYPE must leave room for NUL terminator");
KEEL_STATIC_ASSERT(sizeof(FW_META_BUILD_TIME) <= sizeof(((keel_fw_info_t *)0)->build_time),
                   "FW_META_BUILD_TIME must leave room for NUL terminator");

#if defined(__APPLE__)
#define KEEL_FW_INFO_ATTR KEEL_USED KEEL_SECTION("__DATA,fw_info")
#else
#define KEEL_FW_INFO_ATTR KEEL_USED KEEL_SECTION(".fw_info")
#endif

static const keel_fw_info_t g_fw_info KEEL_FW_INFO_ATTR = {
    .magic = KEEL_FW_INFO_MAGIC,
    .abi_major = KEEL_FW_INFO_ABI_MAJOR,
    .struct_size = (uint16_t)sizeof(keel_fw_info_t),
    .fw_id = FW_META_FW_ID,
    .hdr_reserved = 0u,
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

const keel_fw_info_t *keel_fw_info_get(void)
{
    return &g_fw_info;
}

bool keel_fw_info_decode_raw(const uint8_t *buf, size_t buf_cap, keel_fw_info_t *out_info)
{
    uint32_t magic = 0u;
    uint16_t abi_major = 0u;
    uint16_t wire_size = 0u;
    size_t copy_len = 0u;

    if ((buf == NULL) || (out_info == NULL) || (buf_cap < KEEL_FW_INFO_MIN_SIZE))
    {
        return false;
    }

    (void)memcpy(&magic, &buf[0], sizeof(magic));
    (void)memcpy(&abi_major, &buf[4], sizeof(abi_major));
    (void)memcpy(&wire_size, &buf[6], sizeof(wire_size));

    if ((magic != KEEL_FW_INFO_MAGIC) || (abi_major != KEEL_FW_INFO_ABI_MAJOR))
    {
        return false;
    }
    if ((wire_size < KEEL_FW_INFO_MIN_SIZE) || ((size_t)wire_size > buf_cap) ||
        ((wire_size % 4u) != 0u))
    {
        return false;
    }

    (void)memset(out_info, 0, sizeof(*out_info));
    copy_len = ((size_t)wire_size < sizeof(*out_info)) ? (size_t)wire_size : sizeof(*out_info);
    (void)memcpy(out_info, buf, copy_len);
    out_info->struct_size = wire_size;

    out_info->target[sizeof(out_info->target) - 1u] = '\0';
    out_info->board[sizeof(out_info->board) - 1u] = '\0';
    out_info->board_rev[sizeof(out_info->board_rev) - 1u] = '\0';
    out_info->git_hash[sizeof(out_info->git_hash) - 1u] = '\0';
    out_info->build_type[sizeof(out_info->build_type) - 1u] = '\0';
    out_info->build_time[sizeof(out_info->build_time) - 1u] = '\0';
    return true;
}
