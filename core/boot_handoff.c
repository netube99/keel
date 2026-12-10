#include "core/boot_handoff.h"
#include "core/crc.h"

#include <string.h>

KEEL_STATIC_ASSERT(sizeof(keel_boot_handoff_t) == KEEL_BOOT_HANDOFF_V1_SIZE,
                   "keel_boot_handoff_t size changed; update assertions and golden tests");
KEEL_STATIC_ASSERT(sizeof(keel_boot_handoff_t) <= KEEL_BOOT_HANDOFF_MAX_SIZE,
                   "keel_boot_handoff_t exceeds KEEL_BOOT_HANDOFF_MAX_SIZE");
KEEL_STATIC_ASSERT((sizeof(keel_boot_handoff_t) % 4u) == 0u,
                   "keel_boot_handoff_t size must remain 4-byte aligned");

/* Frozen 20-byte header offsets */
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, magic) == 0u, "magic offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, magic_inv) == 4u, "magic_inv offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, abi_major) == 8u, "abi_major offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, struct_size) == 10u, "struct_size offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, flags) == 12u, "flags offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, hdr_reserved) == 14u,
                   "hdr_reserved offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, crc32) == 16u, "crc32 offset drifted");

/* Frozen V1.0 payload offsets */
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, reset_cause) == 20u, "reset_cause offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, reset_raw) == 24u, "reset_raw offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, boot_caps) == 28u, "boot_caps offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, boot_ver_major) == 32u,
                   "boot_ver_major offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, boot_ver_minor) == 34u,
                   "boot_ver_minor offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, boot_ver_patch) == 36u,
                   "boot_ver_patch offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, active_slot_id) == 38u,
                   "active_slot_id offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, req_cmd) == 40u, "req_cmd offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, req_target_id) == 42u,
                   "req_target_id offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, boot_attempts) == 44u,
                   "boot_attempts offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, reserved) == 46u, "reserved offset drifted");
KEEL_STATIC_ASSERT(offsetof(keel_boot_handoff_t, cmd_arg) == 48u, "cmd_arg offset drifted");

uint32_t keel_boot_handoff_crc32_raw(const uint8_t *buf, uint16_t wire_size)
{
    uint32_t crc = KEEL_CRC32_INIT;

    if ((buf == NULL) || (wire_size < KEEL_BOOT_HANDOFF_HDR_SIZE))
    {
        return 0u;
    }

    /* Hash bytes [0..15] (header before crc32) and [20..wire_size) (payload) */
    crc = keel_crc32_update(crc, buf, 16u);
    if (wire_size > KEEL_BOOT_HANDOFF_HDR_SIZE)
    {
        crc = keel_crc32_update(crc, &buf[KEEL_BOOT_HANDOFF_HDR_SIZE],
                                (size_t)(wire_size - KEEL_BOOT_HANDOFF_HDR_SIZE));
    }
    return ~crc;
}

void keel_boot_handoff_init(keel_boot_handoff_t *pkt)
{
    if (pkt == NULL)
    {
        return;
    }

    (void)memset(pkt, 0, sizeof(*pkt));
    pkt->magic = KEEL_BOOT_HANDOFF_MAGIC;
    pkt->magic_inv = ~KEEL_BOOT_HANDOFF_MAGIC;
    pkt->abi_major = KEEL_BOOT_HANDOFF_ABI_MAJOR;
    pkt->struct_size = (uint16_t)sizeof(*pkt);
}

void keel_boot_handoff_seal(keel_boot_handoff_t *pkt)
{
    if (pkt == NULL)
    {
        return;
    }

    pkt->magic = KEEL_BOOT_HANDOFF_MAGIC;
    pkt->magic_inv = ~KEEL_BOOT_HANDOFF_MAGIC;
    pkt->abi_major = KEEL_BOOT_HANDOFF_ABI_MAJOR;
    pkt->struct_size = (uint16_t)sizeof(*pkt);
    pkt->hdr_reserved = 0u;
    pkt->crc32 = keel_boot_handoff_crc32_raw((const uint8_t *)pkt, pkt->struct_size);
}

bool keel_boot_handoff_validate_raw(const uint8_t *buf, size_t buf_cap, uint16_t *out_wire_size)
{
    uint32_t magic = 0u;
    uint32_t magic_inv = 0u;
    uint16_t abi_major = 0u;
    uint16_t wire_size = 0u;
    uint32_t stored_crc = 0u;
    uint32_t calc_crc = 0u;
    size_t max_cap = buf_cap;

    if ((buf == NULL) || (buf_cap < KEEL_BOOT_HANDOFF_HDR_SIZE))
    {
        return false;
    }
    if (max_cap > KEEL_BOOT_HANDOFF_MAX_SIZE)
    {
        max_cap = KEEL_BOOT_HANDOFF_MAX_SIZE;
    }

    (void)memcpy(&magic, &buf[0], sizeof(magic));
    (void)memcpy(&magic_inv, &buf[4], sizeof(magic_inv));
    (void)memcpy(&abi_major, &buf[8], sizeof(abi_major));
    (void)memcpy(&wire_size, &buf[10], sizeof(wire_size));
    (void)memcpy(&stored_crc, &buf[16], sizeof(stored_crc));

    if ((magic != KEEL_BOOT_HANDOFF_MAGIC) || (magic_inv != ~KEEL_BOOT_HANDOFF_MAGIC))
    {
        return false;
    }
    if (abi_major != KEEL_BOOT_HANDOFF_ABI_MAJOR)
    {
        return false;
    }
    if ((wire_size < KEEL_BOOT_HANDOFF_HDR_SIZE) || ((size_t)wire_size > max_cap) ||
        ((wire_size % 4u) != 0u))
    {
        return false;
    }

    calc_crc = keel_boot_handoff_crc32_raw(buf, wire_size);
    if (calc_crc != stored_crc)
    {
        return false;
    }

    if (out_wire_size != NULL)
    {
        *out_wire_size = wire_size;
    }
    return true;
}

bool keel_boot_handoff_decode_raw(const uint8_t *buf, size_t buf_cap, keel_boot_handoff_t *out_pkt)
{
    uint16_t wire_size = 0u;
    size_t copy_len = 0u;

    if (out_pkt == NULL)
    {
        return false;
    }
    if (!keel_boot_handoff_validate_raw(buf, buf_cap, &wire_size))
    {
        return false;
    }

    (void)memset(out_pkt, 0, sizeof(*out_pkt));
    copy_len = ((size_t)wire_size < sizeof(*out_pkt)) ? (size_t)wire_size : sizeof(*out_pkt);
    (void)memcpy(out_pkt, buf, copy_len);
    out_pkt->struct_size = wire_size;
    return true;
}

bool keel_boot_slot_validate(const keel_boot_slot_view_t *view, keel_fw_info_t *out_info)
{
    keel_fw_info_t info;
    uint32_t slot_end = 0u;

    if ((view == NULL) || (view->fw_info_raw == NULL))
    {
        return false;
    }
    if ((view->vtor_align == 0u) || ((view->vtor_align & (view->vtor_align - 1u)) != 0u))
    {
        return false;
    }
    if (((view->slot_origin & (view->vtor_align - 1u)) != 0u) ||
        (view->slot_size <= view->fw_info_offset) ||
        (view->slot_origin > (UINT32_MAX - view->slot_size)))
    {
        return false;
    }

    slot_end = view->slot_origin + view->slot_size;

    if ((view->ram_end <= view->ram_origin) || (view->initial_sp <= view->ram_origin) ||
        (view->initial_sp > view->ram_end) || ((view->initial_sp & 7u) != 0u))
    {
        return false;
    }
    if (((view->reset_handler & 1u) == 0u) || (view->reset_handler < view->slot_origin) ||
        (view->reset_handler >= slot_end))
    {
        return false;
    }

    if (!keel_fw_info_decode_raw(view->fw_info_raw, view->fw_info_cap, &info))
    {
        return false;
    }
    if ((info.fw_id == 0u) ||
        ((view->expected_fw_id != 0u) && (info.fw_id != view->expected_fw_id)) ||
        (info.image_origin != view->slot_origin))
    {
        return false;
    }

    if (out_info != NULL)
    {
        *out_info = info;
    }
    return true;
}

uint32_t keel_boot_token_encode(const keel_boot_token_t *tok)
{
    uint32_t word = ((uint32_t)KEEL_BOOT_TOKEN_MAGIC) << 16u;

    if (tok == NULL)
    {
        return word;
    }

    word |= ((uint32_t)(tok->target_slot_id & 0x0Fu)) << 12u;
    word |= ((uint32_t)(tok->mode & 0x0Fu)) << 8u;
    word |= ((uint32_t)(tok->attempts & 0x0Fu)) << 4u;
    word |= (uint32_t)(tok->flags & 0x0Fu);
    return word;
}

bool keel_boot_token_decode(uint32_t raw, uint32_t raw_inv, keel_boot_token_t *out_tok)
{
    if ((raw_inv != ~raw) || (((raw >> 16u) & 0xFFFFu) != KEEL_BOOT_TOKEN_MAGIC))
    {
        return false;
    }

    if (out_tok != NULL)
    {
        out_tok->target_slot_id = (uint8_t)((raw >> 12u) & 0x0Fu);
        out_tok->mode = (uint8_t)((raw >> 8u) & 0x0Fu);
        out_tok->attempts = (uint8_t)((raw >> 4u) & 0x0Fu);
        out_tok->flags = (uint8_t)(raw & 0x0Fu);
    }
    return true;
}
