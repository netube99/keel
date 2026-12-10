#ifndef CORE_BOOT_HANDOFF_H
#define CORE_BOOT_HANDOFF_H

#include "core/fw_info.h"
#include "core/reset.h"
#include "core/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define KEEL_BOOT_HANDOFF_MAGIC 0x4B424F54u /* "KBOT" */
#define KEEL_BOOT_HANDOFF_ABI_MAJOR 1u
#define KEEL_BOOT_HANDOFF_HDR_SIZE 20u
#define KEEL_BOOT_HANDOFF_V1_SIZE 52u
#define KEEL_BOOT_HANDOFF_MAX_SIZE 128u

/* Header flags */
#define KEEL_BOOT_HANDOFF_FLAG_HANDED_OFF (1u << 0u)

/* Runtime Bootloader capability bits (auto-derived from Boot feature table) */
#define KEEL_BOOT_CAP_MULTI_SLOT (1u << 0u)
#define KEEL_BOOT_CAP_FAST_WAKEUP (1u << 1u)
#define KEEL_BOOT_CAP_DFU (1u << 2u)
#define KEEL_BOOT_CAP_ROLLBACK (1u << 3u)

/* App <-> Boot one-shot request commands */
typedef enum
{
    KEEL_BOOT_CMD_NONE = 0u,
    KEEL_BOOT_CMD_BOOT_TARGET = 1u,
    KEEL_BOOT_CMD_DFU = 2u,
    KEEL_BOOT_CMD_RECOVERY = 3u,
} keel_boot_cmd_t;

/* Tier-1 persistent backup token (8 bytes: token + ~token, survives Standby) */
#define KEEL_BOOT_TOKEN_MAGIC 0xB007u

typedef enum
{
    KEEL_BOOT_TOKEN_MODE_NORMAL = 0u,
    KEEL_BOOT_TOKEN_MODE_STANDBY_FAST = 1u,
    KEEL_BOOT_TOKEN_MODE_DFU = 2u,
    KEEL_BOOT_TOKEN_MODE_BOOT_TARGET = 3u,
} keel_boot_token_mode_t;

#define KEEL_BOOT_TOKEN_FLAG_CONFIRMED (1u << 0u)
#define KEEL_BOOT_TOKEN_MAX_SLOT_ID 15u

typedef struct
{
    uint8_t target_slot_id; /* 4-bit: 0..15 (executable slot ID; equals fw_id in 1:1 maps) */
    uint8_t mode;           /* 4-bit: keel_boot_token_mode_t */
    uint8_t attempts;       /* 4-bit: 0..15 */
    uint8_t flags;          /* 4-bit: KEEL_BOOT_TOKEN_FLAG_* */
} keel_boot_token_t;

/**
 * @brief Check whether a decoded handoff packet from a peer contains @p field.
 *
 * Uses compiler-populated struct_size rather than a manually maintained minor version.
 */
#define KEEL_BOOT_HANDOFF_HAS_FIELD(pkt, field) \
    ((pkt)->struct_size >= (uint16_t)(offsetof(keel_boot_handoff_t, field) + sizeof((pkt)->field)))

/**
 * @brief Cross-reset Boot <-> App handoff packet placed in fixed top-of-SRAM RAM_HANDOFF.
 *
 * Frozen 20-byte header with crc32 at fixed offset 16 covering [0..15] + [20..struct_size).
 * Future fields may ONLY be appended at the end; existing field offsets are immutable.
 */
typedef struct
{
    /* Frozen 20-byte header */
    uint32_t magic;
    uint32_t magic_inv;
    uint16_t abi_major;
    uint16_t struct_size;
    uint16_t flags;
    uint16_t hdr_reserved;
    uint32_t crc32;

    /* V1.0 payload (offsets 20..51, total 52 bytes) */
    uint32_t reset_cause;
    uint32_t reset_raw;
    uint32_t boot_caps;
    uint16_t boot_ver_major;
    uint16_t boot_ver_minor;
    uint16_t boot_ver_patch;
    uint16_t active_slot_id;
    uint16_t req_cmd;
    uint16_t req_target_id;
    uint16_t boot_attempts;
    uint16_t reserved;
    uint32_t cmd_arg;
} keel_boot_handoff_t;

/**
 * @brief Zero-initialize @p pkt and populate immutable header defaults.
 */
void keel_boot_handoff_init(keel_boot_handoff_t *pkt);

/**
 * @brief Stamp magic, abi_major, sizeof(*pkt), and prefix-skipping CRC32 into @p pkt.
 */
void keel_boot_handoff_seal(keel_boot_handoff_t *pkt);

/**
 * @brief Validate a raw byte buffer against the frozen header and CRC32 over [0..15]+[20..size).
 * @param buf           Pointer to raw retained RAM buffer.
 * @param buf_cap       Maximum readable capacity in bytes (capped by KEEL_BOOT_HANDOFF_MAX_SIZE).
 * @param out_wire_size Optional output receiving the validated wire struct_size.
 * @return true if valid and compatible with KEEL_BOOT_HANDOFF_ABI_MAJOR.
 */
bool keel_boot_handoff_validate_raw(const uint8_t *buf, size_t buf_cap, uint16_t *out_wire_size);

/**
 * @brief Validate and decode a raw buffer into @p out_pkt with forward/backward size handling.
 *
 * - Newer peer (wire_size > sizeof(*out_pkt)): CRC validates all wire_size bytes; trailing
 *   unknown bytes are safely ignored; out_pkt->struct_size preserves the peer wire_size.
 * - Older peer (wire_size < sizeof(*out_pkt)): missing trailing fields default to 0;
 *   out_pkt->struct_size preserves the peer wire_size so KEEL_BOOT_HANDOFF_HAS_FIELD() is exact.
 */
bool keel_boot_handoff_decode_raw(const uint8_t *buf, size_t buf_cap, keel_boot_handoff_t *out_pkt);

/**
 * @brief Compute raw 32-bit CRC32 used by handoff packets (IEEE 802.3 polynomial).
 */
uint32_t keel_boot_handoff_crc32_raw(const uint8_t *buf, uint16_t wire_size);

/**
 * @brief Hardware-agnostic slot & Cortex-M vector-table view for shared slot validation.
 */
typedef struct
{
    uint32_t slot_origin;
    uint32_t slot_size;
    uint32_t vtor_align;
    uint32_t fw_info_offset;
    uint32_t ram_origin;
    uint32_t ram_end;
    uint16_t expected_fw_id;
    uint32_t initial_sp;
    uint32_t reset_handler;
    const uint8_t *fw_info_raw;
    size_t fw_info_cap;
} keel_boot_slot_view_t;

/**
 * @brief Validate a slot's alignment, initial SP, Thumb reset handler, and fixed-offset fw_info.
 *
 * Shared by Cortex-M BSPs and host_sim so host tests exercise the exact same validation logic.
 */
bool keel_boot_slot_validate(const keel_boot_slot_view_t *view, keel_fw_info_t *out_info);

/**
 * @brief Pack a Tier-1 persistent backup token into a 32-bit word (pair with ~raw).
 */
uint32_t keel_boot_token_encode(const keel_boot_token_t *tok);

/**
 * @brief Validate and unpack a Tier-1 backup token word pair (raw, raw_inv).
 */
bool keel_boot_token_decode(uint32_t raw, uint32_t raw_inv, keel_boot_token_t *out_tok);

#ifdef __cplusplus
}
#endif

#endif /* CORE_BOOT_HANDOFF_H */
