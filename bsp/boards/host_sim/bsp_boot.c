#include "bsp/keel_boot.h"
#include "host_port.h"
#include "keel_memory_map.h"

#include "core/boot_handoff.h"
#include "core/types.h"

#include <stdlib.h>

keel_err_t keel_boot_handoff_read(keel_boot_handoff_t *out_pkt)
{
    uint8_t raw[KEEL_BOOT_HANDOFF_MAX_SIZE];

    if (out_pkt == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

#if KEEL_MEM_HANDOFF_RAM_SIZE > 0u
    if (!host_sim_handoff_read_raw(raw, KEEL_MEM_HANDOFF_RAM_SIZE))
    {
        return KEEL_ERR_NOT_FOUND;
    }
    if (!keel_boot_handoff_decode_raw(raw, KEEL_MEM_HANDOFF_RAM_SIZE, out_pkt))
    {
        return KEEL_ERR_NOT_FOUND;
    }
    return KEEL_OK;
#else
    KEEL_UNUSED(raw);
    return KEEL_ERR_NOT_FOUND;
#endif
}

keel_err_t keel_boot_handoff_write(const keel_boot_handoff_t *pkt)
{
    if (pkt == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

#if KEEL_MEM_HANDOFF_RAM_SIZE > 0u
    keel_boot_handoff_t sealed = *pkt;

    keel_boot_handoff_seal(&sealed);
    host_sim_handoff_write_raw((const uint8_t *)&sealed, sizeof(sealed));
    return KEEL_OK;
#else
    return KEEL_ERR_NOT_SUPPORTED;
#endif
}

bool keel_boot_inherit_reset(uint32_t *out_cause, uint32_t *out_raw)
{
    keel_boot_handoff_t handoff;

    if ((keel_boot_handoff_read(&handoff) == KEEL_OK) &&
        ((handoff.flags & KEEL_BOOT_HANDOFF_FLAG_HANDED_OFF) != 0u))
    {
        if (out_cause != NULL)
        {
            *out_cause = handoff.reset_cause;
        }
        if (out_raw != NULL)
        {
            *out_raw = handoff.reset_raw;
        }
        handoff.flags = (uint16_t)(handoff.flags & (uint16_t)(~KEEL_BOOT_HANDOFF_FLAG_HANDED_OFF));
        KEEL_IGNORE_RESULT(keel_boot_handoff_write(&handoff));
        return true;
    }
    return false;
}

bool keel_boot_token_read(keel_boot_token_t *out_tok)
{
    uint32_t raw = 0u;
    uint32_t raw_inv = 0u;

    if (!host_sim_bpr_read(&raw, &raw_inv))
    {
        return false;
    }
    return keel_boot_token_decode(raw, raw_inv, out_tok);
}

keel_err_t keel_boot_token_write(const keel_boot_token_t *tok)
{
    uint32_t raw = 0u;

    if (tok == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    raw = keel_boot_token_encode(tok);
    host_sim_bpr_write(raw, ~raw);
    return KEEL_OK;
}

void keel_boot_token_clear(void)
{
    host_sim_bpr_clear();
}

keel_err_t keel_boot_slot_inspect(uint16_t slot_id, keel_fw_info_t *out_info)
{
    return host_sim_slot_inspect(slot_id, out_info);
}

void keel_boot_confirm_image(void)
{
    keel_boot_token_t tok = {
        .target_slot_id = (uint8_t)(KEEL_MEM_ACTIVE_SLOT_ID & 0x0Fu),
        .mode = (uint8_t)KEEL_BOOT_TOKEN_MODE_NORMAL,
        .attempts = 0u,
        .flags = KEEL_BOOT_TOKEN_FLAG_CONFIRMED,
    };

    KEEL_IGNORE_RESULT(keel_boot_token_write(&tok));
}

KEEL_NORETURN void keel_boot_jump(uint16_t slot_id)
{
    host_boot_trap_event_t ev = {
        .kind = HOST_BOOT_TRAP_JUMP,
        .target_slot_id = slot_id,
        .cmd = KEEL_BOOT_CMD_NONE,
        .cmd_arg = 0u,
        .err = KEEL_OK,
    };

    host_sim_dispatch_trap(&ev);
    exit(0);
}

KEEL_NORETURN void keel_boot_reboot_to(uint16_t target_slot_id, keel_boot_cmd_t cmd,
                                       uint32_t cmd_arg)
{
    keel_boot_handoff_t handoff;
    keel_boot_token_t tok = {
        .target_slot_id = (uint8_t)(target_slot_id & 0x0Fu),
        .mode = (cmd == KEEL_BOOT_CMD_DFU) ? (uint8_t)KEEL_BOOT_TOKEN_MODE_DFU
                                           : (uint8_t)KEEL_BOOT_TOKEN_MODE_BOOT_TARGET,
        .attempts = 0u,
        .flags = 0u,
    };
    host_boot_trap_event_t ev = {
        .kind = HOST_BOOT_TRAP_REBOOT,
        .target_slot_id = target_slot_id,
        .cmd = cmd,
        .cmd_arg = cmd_arg,
        .err = KEEL_OK,
    };

    keel_boot_handoff_init(&handoff);
    handoff.req_cmd = (uint16_t)cmd;
    handoff.req_target_id = target_slot_id;
    handoff.cmd_arg = cmd_arg;

    KEEL_IGNORE_RESULT(keel_boot_handoff_write(&handoff));
    KEEL_IGNORE_RESULT(keel_boot_token_write(&tok));
    host_sim_dispatch_trap(&ev);
    exit(0);
}
