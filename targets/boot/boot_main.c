#include "bsp/bsp.h"
#include "bsp/bsp_boot.h"
#include "core/boot_handoff.h"
#include "core/entry.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/types.h"

#define BOOT_MAX_UNCONFIRMED_ATTEMPTS 3u

typedef struct
{
    uint32_t cap_bit;
} boot_feature_entry_t;

/*
 * Single source of truth for Bootloader runtime capabilities: adding or removing
 * a feature entry here automatically updates handoff.boot_caps with zero manual sync.
 */
static const boot_feature_entry_t g_boot_features[] = {
    {.cap_bit = BOOT_CAP_MULTI_SLOT},
    {.cap_bit = BOOT_CAP_FAST_WAKEUP},
    {.cap_bit = BOOT_CAP_ROLLBACK},
};

static uint32_t boot_compute_caps(void)
{
    uint32_t caps = 0u;

    for (size_t i = 0u; i < ARRAY_SIZE(g_boot_features); i++)
    {
        caps |= g_boot_features[i].cap_bit;
    }
    return caps;
}

static CORE_NORETURN void boot_commit_handoff_and_jump(uint16_t target_fw_id, uint32_t reset_cause,
                                                       uint32_t reset_raw, uint16_t attempts)
{
    boot_handoff_t handoff;
    const fw_info_t *self_info = fw_info_get();

    boot_handoff_init(&handoff);
    handoff.flags = BOOT_HANDOFF_FLAG_HANDED_OFF;
    handoff.reset_cause = reset_cause;
    handoff.reset_raw = reset_raw;
    handoff.boot_caps = boot_compute_caps();
    if (self_info != NULL)
    {
        handoff.boot_ver_major = self_info->ver_major;
        handoff.boot_ver_minor = self_info->ver_minor;
        handoff.boot_ver_patch = self_info->ver_patch;
    }
    handoff.active_fw_id = target_fw_id;
    handoff.boot_attempts = attempts;

    CORE_IGNORE_RESULT(bsp_boot_handoff_write(&handoff));
    bsp_boot_jump(target_fw_id);
}

int keel_target_run(uint32_t max_cycles)
{
    uint32_t reset_raw = 0u;
    uint32_t reset_cause = bsp_boot_hw_reset_cause(&reset_raw);
    boot_token_t tok = {0u, 0u, 0u, 0u};
    bool has_tok = bsp_boot_token_read(&tok);
    boot_handoff_t prev_handoff;
    bool has_prev_handoff = (bsp_boot_handoff_read(&prev_handoff) == KEEL_OK);
    fw_info_t slot_info;
    uint16_t target_fw_id = FW_ID_APP;
    uint16_t next_attempts = 0u;

    UNUSED(max_cycles);

    /*
     * Fast-path Standby wakeup: stays on reset-default RC clock with zero PLL,
     * zero UART, and zero WDT overhead; jumps straight back to sleeping owner.
     */
    if (((reset_cause & BOOT_RESET_STANDBY) != 0u) && has_tok &&
        (tok.mode == (uint8_t)BOOT_TOKEN_MODE_STANDBY_FAST) && (tok.target_fw_id != 0u))
    {
        uint16_t wake_fw_id = (uint16_t)tok.target_fw_id;
        if (bsp_boot_slot_inspect(wake_fw_id, &slot_info) == KEEL_OK)
        {
            tok.mode = (uint8_t)BOOT_TOKEN_MODE_NORMAL;
            CORE_IGNORE_RESULT(bsp_boot_token_write(&tok));
            boot_commit_handoff_and_jump(wake_fw_id, reset_cause, reset_raw, 0u);
        }
    }

    /* Inspect (never clear!) any persisted App fault record for crash-loop visibility */
    (void)bsp_peek_fault(NULL);

    /* Resolve requested target from Tier-2 handoff or Tier-1 persistent token */
    if (has_prev_handoff && (prev_handoff.req_cmd == (uint16_t)BOOT_CMD_BOOT_TARGET) &&
        (prev_handoff.req_target_id != 0u))
    {
        target_fw_id = prev_handoff.req_target_id;
    }
    else if (has_tok && (tok.target_fw_id != 0u) &&
             ((tok.mode == (uint8_t)BOOT_TOKEN_MODE_BOOT_TARGET) ||
              ((tok.flags & BOOT_TOKEN_FLAG_CONFIRMED) == 0u)))
    {
        target_fw_id = (uint16_t)tok.target_fw_id;
    }

    /* Rollback protection: if an unconfirmed image failed repeatedly, fall back to primary app */
    if (has_tok && ((tok.flags & BOOT_TOKEN_FLAG_CONFIRMED) == 0u) &&
        (tok.attempts >= BOOT_MAX_UNCONFIRMED_ATTEMPTS))
    {
        target_fw_id = FW_ID_APP;
        tok.attempts = 0u;
    }

    if (bsp_boot_slot_inspect(target_fw_id, &slot_info) != KEEL_OK)
    {
        if ((target_fw_id != FW_ID_APP) &&
            (bsp_boot_slot_inspect(FW_ID_APP, &slot_info) == KEEL_OK))
        {
            target_fw_id = FW_ID_APP;
        }
        else
        {
            bsp_fatal(KEEL_ERR_FAIL);
        }
    }

    /* Track unconfirmed boot attempts in Tier-1 token */
    if (has_tok && (tok.target_fw_id == (uint8_t)(target_fw_id & 0x0Fu)) &&
        ((tok.flags & BOOT_TOKEN_FLAG_CONFIRMED) != 0u) &&
        (tok.mode == (uint8_t)BOOT_TOKEN_MODE_NORMAL))
    {
        next_attempts = 0u;
    }
    else
    {
        uint8_t cur_attempts =
            (has_tok && (tok.target_fw_id == (uint8_t)(target_fw_id & 0x0Fu))) ? tok.attempts : 0u;
        if (cur_attempts < 15u)
        {
            cur_attempts++;
        }
        tok.target_fw_id = (uint8_t)(target_fw_id & 0x0Fu);
        tok.mode = (uint8_t)BOOT_TOKEN_MODE_NORMAL;
        tok.attempts = cur_attempts;
        tok.flags = 0u;
        CORE_IGNORE_RESULT(bsp_boot_token_write(&tok));
        next_attempts = (uint16_t)cur_attempts;
    }

    boot_commit_handoff_and_jump(target_fw_id, reset_cause, reset_raw, next_attempts);
}
