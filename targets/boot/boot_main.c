#include "bsp/bsp.h"
#include "bsp/bsp_boot.h"
#include "core/boot_handoff.h"
#include "core/entry.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/types.h"

#define BOOT_MAX_UNCONFIRMED_ATTEMPTS 3u

/* Single source of truth for Bootloader features: gates code blocks and boot_caps directly. */
#ifndef BOOT_FEAT_MULTI_SLOT
#define BOOT_FEAT_MULTI_SLOT 1
#endif
#ifndef BOOT_FEAT_FAST_WAKEUP
#define BOOT_FEAT_FAST_WAKEUP 1
#endif
#ifndef BOOT_FEAT_ROLLBACK
#define BOOT_FEAT_ROLLBACK 1
#endif

#define BOOT_COMPILED_CAPS                                   \
    (((BOOT_FEAT_MULTI_SLOT) ? BOOT_CAP_MULTI_SLOT : 0u) |   \
     ((BOOT_FEAT_FAST_WAKEUP) ? BOOT_CAP_FAST_WAKEUP : 0u) | \
     ((BOOT_FEAT_ROLLBACK) ? BOOT_CAP_ROLLBACK : 0u))

static CORE_NORETURN void boot_commit_handoff_and_jump(uint16_t target_fw_id, uint32_t reset_cause,
                                                       uint32_t reset_raw, uint16_t attempts)
{
    boot_handoff_t handoff;
    const fw_info_t *self_info = fw_info_get();

    boot_handoff_init(&handoff);
    handoff.flags = BOOT_HANDOFF_FLAG_HANDED_OFF;
    handoff.reset_cause = reset_cause;
    handoff.reset_raw = reset_raw;
    handoff.boot_caps = BOOT_COMPILED_CAPS;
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
    fw_info_t slot_info;
    uint16_t target_fw_id = FW_ID_APP;
    uint16_t next_attempts = 0u;

    UNUSED(max_cycles);

#if BOOT_FEAT_FAST_WAKEUP
    /*
     * Fast-path Standby wakeup: stays on reset-default RC clock with zero PLL,
     * zero UART, and zero WDT overhead; jumps straight back to sleeping owner.
     */
    if (((reset_cause & BOOT_RESET_STANDBY) != 0u) && has_tok &&
        (tok.mode == (uint8_t)BOOT_TOKEN_MODE_STANDBY_FAST) && (tok.target_fw_id != 0u) &&
        (tok.target_fw_id != (uint8_t)FW_ID_BOOT))
    {
        uint16_t wake_fw_id = (uint16_t)tok.target_fw_id;
        if (bsp_boot_slot_inspect(wake_fw_id, &slot_info) == KEEL_OK)
        {
            tok.mode = (uint8_t)BOOT_TOKEN_MODE_NORMAL;
            CORE_IGNORE_RESULT(bsp_boot_token_write(&tok));
            boot_commit_handoff_and_jump(wake_fw_id, reset_cause, reset_raw, 0u);
        }
    }
#endif

    /* Inspect (never clear!) any persisted App fault record for crash-loop visibility */
    (void)bsp_peek_fault(NULL);

#if BOOT_FEAT_MULTI_SLOT
    /* Resolve requested target from Tier-2 handoff or Tier-1 persistent token (never FW_ID_BOOT) */
    {
        boot_handoff_t prev_handoff;
        bool has_prev_handoff = (bsp_boot_handoff_read(&prev_handoff) == KEEL_OK);

        if (has_prev_handoff && (prev_handoff.req_cmd == (uint16_t)BOOT_CMD_BOOT_TARGET) &&
            (prev_handoff.req_target_id != 0u) && (prev_handoff.req_target_id != FW_ID_BOOT))
        {
            target_fw_id = prev_handoff.req_target_id;
        }
        else if (has_tok && (tok.target_fw_id != 0u) && (tok.target_fw_id != (uint8_t)FW_ID_BOOT) &&
                 ((tok.mode == (uint8_t)BOOT_TOKEN_MODE_BOOT_TARGET) ||
                  ((tok.flags & BOOT_TOKEN_FLAG_CONFIRMED) == 0u)))
        {
            target_fw_id = (uint16_t)tok.target_fw_id;
        }
    }
#endif

#if BOOT_FEAT_ROLLBACK
    /* Rollback protection: fall back to primary app, or enter fatal if primary itself failed */
    if (has_tok && ((tok.flags & BOOT_TOKEN_FLAG_CONFIRMED) == 0u) &&
        (tok.attempts >= BOOT_MAX_UNCONFIRMED_ATTEMPTS) &&
        (target_fw_id == (uint16_t)tok.target_fw_id))
    {
        if (target_fw_id == FW_ID_APP)
        {
            bsp_fatal(KEEL_ERR_STATE);
        }
        target_fw_id = FW_ID_APP;
        tok.attempts = 0u;
    }
#endif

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

#if BOOT_FEAT_ROLLBACK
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
#endif

    boot_commit_handoff_and_jump(target_fw_id, reset_cause, reset_raw, next_attempts);
}
