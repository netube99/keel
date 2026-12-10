#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"
#include "core/boot_handoff.h"
#include "core/entry.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/reset.h"
#include "core/types.h"

#define DEMO_BOOT_MAX_UNCONFIRMED_ATTEMPTS 3u
#define DEMO_BOOT_SELF_SLOT_ID 1u
#define DEMO_BOOT_PRIMARY_SLOT_ID 2u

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

#define DEMO_BOOT_COMPILED_CAPS                                   \
    (((BOOT_FEAT_MULTI_SLOT) ? KEEL_BOOT_CAP_MULTI_SLOT : 0u) |   \
     ((BOOT_FEAT_FAST_WAKEUP) ? KEEL_BOOT_CAP_FAST_WAKEUP : 0u) | \
     ((BOOT_FEAT_ROLLBACK) ? KEEL_BOOT_CAP_ROLLBACK : 0u))

static KEEL_NORETURN void demo_boot_commit_handoff_and_jump(uint16_t target_slot_id,
                                                            uint32_t reset_cause,
                                                            uint32_t reset_raw, uint16_t attempts)
{
    keel_boot_handoff_t handoff;
    const keel_fw_info_t *self_info = keel_fw_info_get();

    keel_boot_handoff_init(&handoff);
    handoff.flags = KEEL_BOOT_HANDOFF_FLAG_HANDED_OFF;
    handoff.reset_cause = reset_cause;
    handoff.reset_raw = reset_raw;
    handoff.boot_caps = DEMO_BOOT_COMPILED_CAPS;
    if (self_info != NULL)
    {
        handoff.boot_ver_major = self_info->ver_major;
        handoff.boot_ver_minor = self_info->ver_minor;
        handoff.boot_ver_patch = self_info->ver_patch;
    }
    handoff.active_slot_id = target_slot_id;
    handoff.boot_attempts = attempts;

    KEEL_IGNORE_RESULT(keel_boot_handoff_write(&handoff));
    keel_boot_jump(target_slot_id);
}

int keel_target_run(uint32_t max_cycles)
{
    uint32_t reset_raw = 0u;
    uint32_t reset_cause = keel_boot_hw_reset_cause(&reset_raw);
#if BOOT_FEAT_FAST_WAKEUP || BOOT_FEAT_MULTI_SLOT || BOOT_FEAT_ROLLBACK
    keel_boot_token_t tok = {0u, 0u, 0u, 0u};
    bool has_tok = keel_boot_token_read(&tok);
#endif
    keel_fw_info_t slot_info;
    uint16_t target_slot_id = DEMO_BOOT_PRIMARY_SLOT_ID;
    uint16_t next_attempts = 0u;

    KEEL_UNUSED(max_cycles);

#if BOOT_FEAT_FAST_WAKEUP
    /*
     * Fast-path Standby wakeup: stays on reset-default RC clock with zero PLL,
     * zero UART, and zero WDT overhead; jumps straight back to sleeping owner slot.
     */
    if (((reset_cause & KEEL_RESET_STANDBY) != 0u) && has_tok &&
        (tok.mode == (uint8_t)KEEL_BOOT_TOKEN_MODE_STANDBY_FAST) && (tok.target_slot_id != 0u) &&
        (tok.target_slot_id != (uint8_t)DEMO_BOOT_SELF_SLOT_ID))
    {
        uint16_t wake_slot_id = (uint16_t)tok.target_slot_id;
        if (keel_boot_slot_inspect(wake_slot_id, &slot_info) == KEEL_OK)
        {
            tok.mode = (uint8_t)KEEL_BOOT_TOKEN_MODE_NORMAL;
            KEEL_IGNORE_RESULT(keel_boot_token_write(&tok));
            demo_boot_commit_handoff_and_jump(wake_slot_id, reset_cause, reset_raw, 0u);
        }
    }
#endif

    /* Inspect (never clear!) any persisted App fault record for crash-loop visibility */
    (void)keel_bsp_peek_fault(NULL);

#if BOOT_FEAT_MULTI_SLOT
    /* Resolve requested slot from Tier-2 handoff or Tier-1 persistent token (never Boot's own slot)
     */
    {
        keel_boot_handoff_t prev_handoff;
        bool has_prev_handoff = (keel_boot_handoff_read(&prev_handoff) == KEEL_OK);

        if (has_prev_handoff && (prev_handoff.req_cmd == (uint16_t)KEEL_BOOT_CMD_BOOT_TARGET) &&
            (prev_handoff.req_target_id != 0u) &&
            (prev_handoff.req_target_id != DEMO_BOOT_SELF_SLOT_ID))
        {
            target_slot_id = prev_handoff.req_target_id;
        }
        else if (has_tok && (tok.target_slot_id != 0u) &&
                 (tok.target_slot_id != (uint8_t)DEMO_BOOT_SELF_SLOT_ID) &&
                 ((tok.mode == (uint8_t)KEEL_BOOT_TOKEN_MODE_BOOT_TARGET) ||
                  ((tok.flags & KEEL_BOOT_TOKEN_FLAG_CONFIRMED) == 0u)))
        {
            target_slot_id = (uint16_t)tok.target_slot_id;
        }
    }
#endif

#if BOOT_FEAT_ROLLBACK
    /* Rollback protection: fall back to primary slot, or enter fatal if primary itself failed */
    if (has_tok && ((tok.flags & KEEL_BOOT_TOKEN_FLAG_CONFIRMED) == 0u) &&
        (tok.attempts >= DEMO_BOOT_MAX_UNCONFIRMED_ATTEMPTS) &&
        (target_slot_id == (uint16_t)tok.target_slot_id))
    {
        if (target_slot_id == DEMO_BOOT_PRIMARY_SLOT_ID)
        {
            keel_bsp_fatal(KEEL_ERR_STATE);
        }
        target_slot_id = DEMO_BOOT_PRIMARY_SLOT_ID;
        tok.attempts = 0u;
    }
#endif

    if (keel_boot_slot_inspect(target_slot_id, &slot_info) != KEEL_OK)
    {
        if ((target_slot_id != DEMO_BOOT_PRIMARY_SLOT_ID) &&
            (keel_boot_slot_inspect(DEMO_BOOT_PRIMARY_SLOT_ID, &slot_info) == KEEL_OK))
        {
            target_slot_id = DEMO_BOOT_PRIMARY_SLOT_ID;
        }
        else
        {
            keel_bsp_fatal(KEEL_ERR_FAIL);
        }
    }

#if BOOT_FEAT_ROLLBACK
    /* Track unconfirmed boot attempts in Tier-1 token */
    if (has_tok && (tok.target_slot_id == (uint8_t)(target_slot_id & 0x0Fu)) &&
        ((tok.flags & KEEL_BOOT_TOKEN_FLAG_CONFIRMED) != 0u) &&
        (tok.mode == (uint8_t)KEEL_BOOT_TOKEN_MODE_NORMAL))
    {
        next_attempts = 0u;
    }
    else
    {
        uint8_t cur_attempts =
            (has_tok && (tok.target_slot_id == (uint8_t)(target_slot_id & 0x0Fu))) ? tok.attempts
                                                                                   : 0u;
        if (cur_attempts < 15u)
        {
            cur_attempts++;
        }
        tok.target_slot_id = (uint8_t)(target_slot_id & 0x0Fu);
        tok.mode = (uint8_t)KEEL_BOOT_TOKEN_MODE_NORMAL;
        tok.attempts = cur_attempts;
        tok.flags = 0u;
        KEEL_IGNORE_RESULT(keel_boot_token_write(&tok));
        next_attempts = (uint16_t)cur_attempts;
    }
#endif

    demo_boot_commit_handoff_and_jump(target_slot_id, reset_cause, reset_raw, next_attempts);
}
