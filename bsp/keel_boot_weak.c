#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"
#include "core/types.h"

KEEL_WEAK keel_err_t keel_boot_handoff_read(keel_boot_handoff_t *out_pkt)
{
    if (out_pkt == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    return KEEL_ERR_NOT_FOUND;
}

KEEL_WEAK keel_err_t keel_boot_handoff_write(const keel_boot_handoff_t *pkt)
{
    if (pkt == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    return KEEL_ERR_NOT_SUPPORTED;
}

KEEL_WEAK bool keel_boot_token_read(keel_boot_token_t *out_tok)
{
    KEEL_UNUSED(out_tok);
    return false;
}

KEEL_WEAK keel_err_t keel_boot_token_write(const keel_boot_token_t *tok)
{
    if (tok == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }
    return KEEL_ERR_NOT_SUPPORTED;
}

KEEL_WEAK void keel_boot_token_clear(void)
{
}

KEEL_WEAK uint32_t keel_boot_hw_reset_cause(uint32_t *out_raw)
{
    if (out_raw != NULL)
    {
        *out_raw = 0u;
    }
    return KEEL_RESET_NONE;
}

KEEL_WEAK keel_err_t keel_boot_slot_inspect(uint16_t slot_id, keel_fw_info_t *out_info)
{
    KEEL_UNUSED(slot_id);
    KEEL_UNUSED(out_info);
    return KEEL_ERR_NOT_SUPPORTED;
}

KEEL_WEAK void keel_boot_confirm_image(void)
{
}

KEEL_WEAK KEEL_NORETURN void keel_boot_jump(uint16_t slot_id)
{
    KEEL_UNUSED(slot_id);
    keel_bsp_fatal(KEEL_ERR_NOT_SUPPORTED);
}

KEEL_WEAK KEEL_NORETURN void keel_boot_reboot_to(uint16_t target_slot_id, keel_boot_cmd_t cmd,
                                                 uint32_t cmd_arg)
{
    KEEL_UNUSED(target_slot_id);
    KEEL_UNUSED(cmd);
    KEEL_UNUSED(cmd_arg);
    keel_bsp_fatal(KEEL_ERR_NOT_SUPPORTED);
}

KEEL_WEAK bool keel_boot_inherit_reset(uint32_t *out_cause, uint32_t *out_raw)
{
    if (out_cause != NULL)
    {
        *out_cause = KEEL_RESET_NONE;
    }
    if (out_raw != NULL)
    {
        *out_raw = 0u;
    }
    return false;
}
