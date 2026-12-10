#ifndef BSP_KEEL_BOOT_H
#define BSP_KEEL_BOOT_H

#include "core/boot_handoff.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/types.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Read and validate the cross-reset Boot <-> App handoff packet from RAM_HANDOFF.
 * @return KEEL_OK if valid, KEEL_ERR_NOT_FOUND if absent/cold-boot/standalone.
 */
KEEL_NODISCARD keel_err_t keel_boot_handoff_read(keel_boot_handoff_t *out_pkt);

/**
 * @brief Seal and commit a handoff packet to fixed RAM_HANDOFF (with cache flush).
 * @return KEEL_OK on success, KEEL_ERR_NOT_SUPPORTED in standalone mode (RAM_HANDOFF=0).
 */
KEEL_NODISCARD keel_err_t keel_boot_handoff_write(const keel_boot_handoff_t *pkt);

/**
 * @brief Read and validate the Tier-1 persistent backup token (survives Standby).
 */
bool keel_boot_token_read(keel_boot_token_t *out_tok);

/**
 * @brief Write the Tier-1 persistent backup token (token + ~token).
 */
KEEL_NODISCARD keel_err_t keel_boot_token_write(const keel_boot_token_t *tok);

/**
 * @brief Clear the Tier-1 persistent backup token.
 */
void keel_boot_token_clear(void);

/**
 * @brief Latch and clear MCU hardware reset/wakeup flags directly (idempotent per boot).
 * @param out_raw Optional raw hardware register snapshot.
 * @return Normalized KEEL_RESET_* bitmask.
 */
uint32_t keel_boot_hw_reset_cause(uint32_t *out_raw);

/**
 * @brief Inspect and validate the firmware image stored in executable slot @p slot_id.
 *
 * Verifies vector table bounds, fixed-offset .fw_info magic, expected fw_id (when bound
 * on the slot), and image_origin. Supports both heterogenous multi-firmware slots and
 * homogenous A/B dual-slot OTA layouts sharing a common fw_id.
 */
KEEL_NODISCARD keel_err_t keel_boot_slot_inspect(uint16_t slot_id, keel_fw_info_t *out_info);

/**
 * @brief Confirm the currently running slot image is healthy (clears rollback attempt counter).
 */
void keel_boot_confirm_image(void);

/**
 * @brief Teardown Boot peripherals via keel_boot_pre_jump_hook() and jump to @p slot_id.
 */
KEEL_NORETURN void keel_boot_jump(uint16_t slot_id);

/**
 * @brief Request a slot/mode transition via Tier-1 token + RAM_HANDOFF and trigger soft reset.
 */
KEEL_NORETURN void keel_boot_reboot_to(uint16_t target_slot_id, keel_boot_cmd_t cmd,
                                       uint32_t cmd_arg);

/**
 * @brief Internal multi-firmware hook: inherit latched reset cause from Boot handoff packet.
 * @return true if a one-shot HANDED_OFF packet was consumed, false in standalone/cold boot.
 */
bool keel_boot_inherit_reset(uint32_t *out_cause, uint32_t *out_raw);

/**
 * @brief Optional board teardown hook invoked right before Cortex-M Boot -> App jump.
 * @note  Override in board_core.c to deinit diagnostic UART and restore reset-default clock.
 */
void keel_boot_pre_jump_hook(void);

/**
 * @brief Optional board teardown hook invoked right before keel_boot_reboot_to() soft reset.
 */
void keel_boot_pre_reboot_hook(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_KEEL_BOOT_H */
