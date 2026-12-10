#ifndef KEEL_CMSIS_HEADER
#error \
    "Define KEEL_CMSIS_HEADER via keel_board_add_cortex_m_boot() before compiling cortex_m_boot.c"
#endif

#include KEEL_CMSIS_HEADER
#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"
#include "cortex_m.h"
#include "keel_memory_map.h"

#include "core/boot_handoff.h"
#include "core/fw_info.h"
#include "core/types.h"

#include <string.h>

#if KEEL_MEM_HANDOFF_RAM_SIZE > 0u
static uint8_t g_ram_handoff[KEEL_MEM_HANDOFF_RAM_SIZE] KEEL_USED KEEL_ALIGNED(4)
    KEEL_SECTION(".ram_handoff");
#endif

KEEL_WEAK void keel_boot_pre_jump_hook(void)
{
}

KEEL_WEAK void keel_boot_pre_reboot_hook(void)
{
}

keel_err_t keel_boot_handoff_read(keel_boot_handoff_t *out_pkt)
{
    if (out_pkt == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

#if KEEL_MEM_HANDOFF_RAM_SIZE > 0u
    if (!keel_boot_handoff_decode_raw(g_ram_handoff, sizeof(g_ram_handoff), out_pkt))
    {
        return KEEL_ERR_NOT_FOUND;
    }
    return KEEL_OK;
#else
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
    (void)memcpy(g_ram_handoff, &sealed, sizeof(sealed));
#if defined(__DCACHE_PRESENT) && (__DCACHE_PRESENT == 1U)
    SCB_CleanDCache_by_Addr((uint32_t *)(uintptr_t)g_ram_handoff, (int32_t)sizeof(g_ram_handoff));
#endif
    __DSB();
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

static bool slot_bounds_for_id(uint16_t slot_id, uint32_t *out_origin, uint32_t *out_size,
                               uint16_t *out_expected_fw_id)
{
    bool found = false;

    KEEL_MEM_LOOKUP_EXEC_SLOT(slot_id, out_origin, out_size, out_expected_fw_id, &found);
    return found;
}

keel_err_t keel_boot_slot_inspect(uint16_t slot_id, keel_fw_info_t *out_info)
{
    uint32_t slot_origin = 0u;
    uint32_t slot_size = 0u;
    uint16_t expected_fw_id = 0u;
    uint32_t initial_sp = 0u;
    uint32_t reset_handler = 0u;
    uint32_t ram_end = KEEL_MEM_PHYS_RAM_ORIGIN + KEEL_MEM_USABLE_RAM_SIZE;
    keel_fw_info_t info;

    if (!slot_bounds_for_id(slot_id, &slot_origin, &slot_size, &expected_fw_id))
    {
        return KEEL_ERR_NOT_FOUND;
    }
    if (((slot_origin & (KEEL_MEM_VTOR_ALIGN - 1u)) != 0u) ||
        (slot_size <= KEEL_MEM_FW_INFO_OFFSET))
    {
        return KEEL_ERR_FAIL;
    }

    (void)memcpy(&initial_sp, (const void *)(uintptr_t)slot_origin, sizeof(initial_sp));
    (void)memcpy(&reset_handler, (const void *)(uintptr_t)(slot_origin + 4u),
                 sizeof(reset_handler));

    if ((initial_sp <= KEEL_MEM_PHYS_RAM_ORIGIN) || (initial_sp > ram_end) ||
        ((initial_sp & 7u) != 0u))
    {
        return KEEL_ERR_FAIL;
    }
    if (((reset_handler & 1u) == 0u) || (reset_handler < slot_origin) ||
        (reset_handler >= (slot_origin + slot_size)))
    {
        return KEEL_ERR_FAIL;
    }

    if (!keel_fw_info_decode_raw(
            (const uint8_t *)(uintptr_t)(slot_origin + KEEL_MEM_FW_INFO_OFFSET),
            (size_t)(slot_size - KEEL_MEM_FW_INFO_OFFSET), &info))
    {
        return KEEL_ERR_FAIL;
    }
    if ((info.fw_id == 0u) || ((expected_fw_id != 0u) && (info.fw_id != expected_fw_id)) ||
        (info.image_origin != slot_origin))
    {
        return KEEL_ERR_FAIL;
    }

    if (out_info != NULL)
    {
        *out_info = info;
    }
    return KEEL_OK;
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
    uint32_t slot_origin = 0u;
    uint32_t slot_size = 0u;
    uint16_t expected_fw_id = 0u;

    if (!slot_bounds_for_id(slot_id, &slot_origin, &slot_size, &expected_fw_id))
    {
        keel_bsp_fatal(KEEL_ERR_NOT_FOUND);
    }

    keel_boot_pre_jump_hook();
    keel_bsp_watchdog_kick();
    cortex_m_systick_deinit();
    cortex_m_jump_to_image(slot_origin);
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

    keel_boot_handoff_init(&handoff);
    handoff.req_cmd = (uint16_t)cmd;
    handoff.req_target_id = target_slot_id;
    handoff.cmd_arg = cmd_arg;

    KEEL_IGNORE_RESULT(keel_boot_handoff_write(&handoff));
    KEEL_IGNORE_RESULT(keel_boot_token_write(&tok));
    keel_boot_pre_reboot_hook();
    keel_bsp_watchdog_kick();
    __DSB();
    NVIC_SystemReset();
    for (;;)
    {
        __WFI();
    }
}
