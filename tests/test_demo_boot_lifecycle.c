#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"
#include "core/boot_handoff.h"
#include "core/entry.h"
#include "core/fw_info.h"
#include "core/reset.h"
#include "core/types.h"
#include "host_port.h"
#include "tests/test_harness.h"

#include <setjmp.h>
#include <stdbool.h>
#include <string.h>

#define TEST_SLOT_ID_BOOT 1u
#define TEST_SLOT_ID_APP_A 2u
#define TEST_SLOT_ID_APP_B 3u

typedef struct
{
    jmp_buf env;
    host_boot_trap_event_t last_ev;
    uint32_t trap_hits;
} boot_test_trap_t;

static boot_test_trap_t g_trap;

static void boot_test_trap_cb(const host_boot_trap_event_t *ev, void *ctx)
{
    boot_test_trap_t *t = (boot_test_trap_t *)ctx;

    TEST_ASSERT(t != NULL);
    TEST_ASSERT(ev != NULL);
    t->last_ev = *ev;
    t->trap_hits++;
    longjmp(t->env, 1);
}

static void run_boot_once(void)
{
    g_trap.trap_hits = 0u;
    host_sim_set_boot_trap(boot_test_trap_cb, &g_trap);
    if (setjmp(g_trap.env) == 0)
    {
        (void)keel_target_run(1u);
        TEST_ASSERT(false); /* Boot must jump or fatal, never return */
    }
    TEST_ASSERT(g_trap.trap_hits == 1u);
}

static void install_slot(uint16_t slot_id, uint16_t fw_id, const char *name, uint32_t origin)
{
    keel_fw_info_t info;

    (void)memset(&info, 0, sizeof(info));
    info.magic = KEEL_FW_INFO_MAGIC;
    info.abi_major = KEEL_FW_INFO_ABI_MAJOR;
    info.struct_size = (uint16_t)sizeof(keel_fw_info_t);
    info.fw_id = fw_id;
    info.image_origin = origin;
    info.ver_major = 1u;
    info.ver_minor = 0u;
    info.ver_patch = 0u;
    (void)memcpy(info.target, name, strlen(name) + 1u);
    host_sim_set_slot_image(slot_id, true, &info);
}

static void test_cold_por_handoff(void)
{
    keel_boot_handoff_t handoff;

    host_sim_retention_reset_all();
    host_sim_trigger_reset(KEEL_RESET_POR);

    run_boot_once();

    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
    TEST_ASSERT(g_trap.last_ev.target_slot_id == TEST_SLOT_ID_APP_A);

    TEST_ASSERT(keel_boot_handoff_read(&handoff) == KEEL_OK);
    TEST_ASSERT((handoff.flags & KEEL_BOOT_HANDOFF_FLAG_HANDED_OFF) != 0u);
    TEST_ASSERT((handoff.reset_cause & KEEL_RESET_POR) != 0u);
    TEST_ASSERT(handoff.active_slot_id == TEST_SLOT_ID_APP_A);
    TEST_ASSERT(handoff.boot_ver_major == 1u);
    TEST_ASSERT((handoff.boot_caps & KEEL_BOOT_CAP_MULTI_SLOT) != 0u);
    TEST_ASSERT((handoff.boot_caps & KEEL_BOOT_CAP_FAST_WAKEUP) != 0u);
    TEST_ASSERT((handoff.boot_caps & KEEL_BOOT_CAP_ROLLBACK) != 0u);
}

static void test_homogenous_ab_dual_slot_ota(void)
{
    keel_boot_handoff_t req;
    keel_boot_handoff_t handoff;
    keel_fw_info_t info_a;
    keel_fw_info_t info_b;

    host_sim_retention_reset_all();
    /* Both Slot A (slot_id=2) and Slot B (slot_id=3) run the SAME app role (KEEL_FW_ID_APP=2) */
    install_slot(TEST_SLOT_ID_APP_A, KEEL_FW_ID_APP, "demo_app", 0x08004000u);
    install_slot(TEST_SLOT_ID_APP_B, KEEL_FW_ID_APP, "demo_app", 0x08022000u);

    TEST_ASSERT(keel_boot_slot_inspect(TEST_SLOT_ID_APP_A, &info_a) == KEEL_OK);
    TEST_ASSERT(keel_boot_slot_inspect(TEST_SLOT_ID_APP_B, &info_b) == KEEL_OK);
    TEST_ASSERT((info_a.fw_id == KEEL_FW_ID_APP) && (info_b.fw_id == KEEL_FW_ID_APP));
    TEST_ASSERT(info_a.image_origin != info_b.image_origin);

    /* Request switch to Slot B via handoff */
    keel_boot_handoff_init(&req);
    req.req_cmd = (uint16_t)KEEL_BOOT_CMD_BOOT_TARGET;
    req.req_target_id = TEST_SLOT_ID_APP_B;
    TEST_ASSERT(keel_boot_handoff_write(&req) == KEEL_OK);

    host_sim_trigger_reset(KEEL_RESET_SW);
    run_boot_once();

    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
    TEST_ASSERT(g_trap.last_ev.target_slot_id == TEST_SLOT_ID_APP_B);
    TEST_ASSERT(keel_boot_handoff_read(&handoff) == KEEL_OK);
    TEST_ASSERT(handoff.active_slot_id == TEST_SLOT_ID_APP_B);
}

static void test_standby_fast_wakeup_with_poisoned_sram(void)
{
    keel_boot_handoff_t handoff;
    keel_boot_token_t wake_tok = {
        .target_slot_id = (uint8_t)TEST_SLOT_ID_APP_B,
        .mode = (uint8_t)KEEL_BOOT_TOKEN_MODE_STANDBY_FAST,
        .attempts = 0u,
        .flags = KEEL_BOOT_TOKEN_FLAG_CONFIRMED,
    };

    host_sim_retention_reset_all();
    install_slot(TEST_SLOT_ID_APP_B, KEEL_FW_ID_APP, "demo_app", 0x08022000u);

    /* App2 writes Tier-1 token before entering Standby; Standby poisons all SRAM with 0xA5 */
    TEST_ASSERT(keel_boot_token_write(&wake_tok) == KEEL_OK);
    host_sim_trigger_reset(KEEL_RESET_STANDBY);
    TEST_ASSERT(keel_boot_handoff_read(&handoff) == KEEL_ERR_NOT_FOUND);

    run_boot_once();

    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
    TEST_ASSERT(g_trap.last_ev.target_slot_id == TEST_SLOT_ID_APP_B);

    TEST_ASSERT(keel_boot_handoff_read(&handoff) == KEEL_OK);
    TEST_ASSERT((handoff.reset_cause & KEEL_RESET_STANDBY) != 0u);
    TEST_ASSERT(handoff.active_slot_id == TEST_SLOT_ID_APP_B);
}

static void test_fault_preserved_across_boot(void)
{
    keel_bsp_fault_info_t injected = {
        .type = KEEL_BSP_FAULT_EXCEPTION,
        .owner_fw_id = KEEL_FW_ID_APP,
        .pc = 0x08005555u,
        .ra = 0x08004444u,
        .sp = 0x20001000u,
        .status = 0x01000000u,
        .aux = {0u, 0u, 0u, 0u},
        .aux_desc = NULL,
        .err = KEEL_ERR_FAIL,
    };
    keel_bsp_fault_info_t readback;

    host_sim_retention_reset_all();
    host_sim_inject_fault(&injected);
    host_sim_trigger_reset(KEEL_RESET_SW);

    run_boot_once();
    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);

    /* Boot MUST NOT clear RAM_FAULT; App must still retrieve its own crash record */
    TEST_ASSERT(keel_bsp_last_fault(&readback));
    TEST_ASSERT(readback.type == KEEL_BSP_FAULT_EXCEPTION);
    TEST_ASSERT(readback.owner_fw_id == KEEL_FW_ID_APP);
    TEST_ASSERT(readback.pc == 0x08005555u);
    TEST_ASSERT(!keel_bsp_last_fault(&readback));
}

static void test_unconfirmed_multi_slot_rollback(void)
{
    keel_boot_token_t switch_tok = {
        .target_slot_id = (uint8_t)TEST_SLOT_ID_APP_B,
        .mode = (uint8_t)KEEL_BOOT_TOKEN_MODE_BOOT_TARGET,
        .attempts = 0u,
        .flags = 0u,
    };

    host_sim_retention_reset_all();
    install_slot(TEST_SLOT_ID_APP_B, KEEL_FW_ID_APP, "demo_app", 0x08022000u);
    TEST_ASSERT(keel_boot_token_write(&switch_tok) == KEEL_OK);

    /* 3 consecutive resets without Slot B calling keel_boot_confirm_image() */
    for (uint32_t i = 0u; i < 3u; i++)
    {
        host_sim_trigger_reset(KEEL_RESET_WDT);
        run_boot_once();
        TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
        TEST_ASSERT(g_trap.last_ev.target_slot_id == TEST_SLOT_ID_APP_B);
    }

    /* 4th reset triggers automatic rollback to primary Slot A */
    host_sim_trigger_reset(KEEL_RESET_WDT);
    run_boot_once();
    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
    TEST_ASSERT(g_trap.last_ev.target_slot_id == TEST_SLOT_ID_APP_A);
}

static void test_unconfirmed_primary_slot_triggers_fatal(void)
{
    host_sim_retention_reset_all();

    /* 3 consecutive unconfirmed boots of primary Slot A */
    for (uint32_t i = 0u; i < 3u; i++)
    {
        host_sim_trigger_reset(KEEL_RESET_WDT);
        run_boot_once();
        TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
        TEST_ASSERT(g_trap.last_ev.target_slot_id == TEST_SLOT_ID_APP_A);
    }

    /* 4th consecutive failure has no fallback -> must enter keel_bsp_fatal instead of looping */
    host_sim_trigger_reset(KEEL_RESET_WDT);
    run_boot_once();
    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_FATAL);
    TEST_ASSERT(g_trap.last_ev.err == KEEL_ERR_STATE);
}

static void test_forbid_boot_self_jump(void)
{
    keel_boot_handoff_t bad_handoff;
    keel_boot_token_t bad_tok = {
        .target_slot_id = (uint8_t)TEST_SLOT_ID_BOOT,
        .mode = (uint8_t)KEEL_BOOT_TOKEN_MODE_STANDBY_FAST,
        .attempts = 0u,
        .flags = KEEL_BOOT_TOKEN_FLAG_CONFIRMED,
    };

    host_sim_retention_reset_all();
    install_slot(TEST_SLOT_ID_BOOT, KEEL_FW_ID_BOOT, "demo_boot", 0x08000000u);

    /* 1. Standby fast-wakeup targeting Boot's own slot must be rejected */
    TEST_ASSERT(keel_boot_token_write(&bad_tok) == KEEL_OK);
    host_sim_trigger_reset(KEEL_RESET_STANDBY);
    run_boot_once();
    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
    TEST_ASSERT(g_trap.last_ev.target_slot_id == TEST_SLOT_ID_APP_A);

    /* 2. Handoff + token requesting Boot's own slot must never self-jump */
    host_sim_retention_reset_all();
    install_slot(TEST_SLOT_ID_BOOT, KEEL_FW_ID_BOOT, "demo_boot", 0x08000000u);
    keel_boot_handoff_init(&bad_handoff);
    bad_handoff.req_cmd = (uint16_t)KEEL_BOOT_CMD_BOOT_TARGET;
    bad_handoff.req_target_id = TEST_SLOT_ID_BOOT;
    TEST_ASSERT(keel_boot_handoff_write(&bad_handoff) == KEEL_OK);
    bad_tok.mode = (uint8_t)KEEL_BOOT_TOKEN_MODE_BOOT_TARGET;
    bad_tok.flags = 0u;
    TEST_ASSERT(keel_boot_token_write(&bad_tok) == KEEL_OK);

    host_sim_trigger_reset(KEEL_RESET_SW);
    run_boot_once();
    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
    TEST_ASSERT(g_trap.last_ev.target_slot_id == TEST_SLOT_ID_APP_A);
}

static void test_reset_epoch_latch_and_idempotency(void)
{
    uint32_t raw1 = 0u;
    uint32_t raw2 = 0u;
    uint32_t raw3 = 0u;

    host_sim_retention_reset_all();
    host_sim_trigger_reset(KEEL_RESET_POR);

    /* Repeated queries within the same boot must stay idempotent and preserve raw value */
    TEST_ASSERT(keel_boot_hw_reset_cause(&raw1) == KEEL_RESET_POR);
    TEST_ASSERT(raw1 == KEEL_RESET_POR);
    TEST_ASSERT(keel_boot_hw_reset_cause(&raw2) == KEEL_RESET_POR);
    TEST_ASSERT(raw2 == KEEL_RESET_POR);
    TEST_ASSERT(strcmp(keel_bsp_reset_reason(), "POR") == 0);

    /* Next simulated reset bumps reset_epoch and replaces latched reset cause cleanly */
    host_sim_trigger_reset(KEEL_RESET_WDT);
    TEST_ASSERT(strcmp(keel_bsp_reset_reason(), "WDT") == 0);
    TEST_ASSERT(keel_boot_hw_reset_cause(&raw3) == KEEL_RESET_WDT);
    TEST_ASSERT(raw3 == KEEL_RESET_WDT);
}

static void test_corrupt_primary_slot_triggers_fatal(void)
{
    host_sim_retention_reset_all();
    host_sim_set_slot_image(TEST_SLOT_ID_APP_A, false, NULL);
    host_sim_trigger_reset(KEEL_RESET_POR);

    run_boot_once();
    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_FATAL);
    TEST_ASSERT(g_trap.last_ev.err == KEEL_ERR_FAIL);
}

static void test_shared_slot_validation_vectors_and_bounds(void)
{
    keel_fw_info_t info;

    host_sim_retention_reset_all();
    install_slot(TEST_SLOT_ID_APP_A, KEEL_FW_ID_APP, "demo_app", 0x08004000u);
    TEST_ASSERT(keel_boot_slot_inspect(TEST_SLOT_ID_APP_A, &info) == KEEL_OK);

    /* 1. Misaligned initial_sp (not 8-byte aligned) must fail */
    host_sim_set_slot_vectors(TEST_SLOT_ID_APP_A, 0x20001004u, 0x08004201u);
    TEST_ASSERT(keel_boot_slot_inspect(TEST_SLOT_ID_APP_A, &info) == KEEL_ERR_FAIL);

    /* 2. Out-of-RAM initial_sp must fail */
    host_sim_set_slot_vectors(TEST_SLOT_ID_APP_A, 0x20020000u, 0x08004201u);
    TEST_ASSERT(keel_boot_slot_inspect(TEST_SLOT_ID_APP_A, &info) == KEEL_ERR_FAIL);

    /* 3. reset_handler missing Thumb bit (bit 0 == 0) must fail */
    host_sim_set_slot_vectors(TEST_SLOT_ID_APP_A, 0x20001000u, 0x08004200u);
    TEST_ASSERT(keel_boot_slot_inspect(TEST_SLOT_ID_APP_A, &info) == KEEL_ERR_FAIL);

    /* 4. reset_handler outside slot bounds must fail */
    host_sim_set_slot_vectors(TEST_SLOT_ID_APP_A, 0x20001000u, 0x08022201u);
    TEST_ASSERT(keel_boot_slot_inspect(TEST_SLOT_ID_APP_A, &info) == KEEL_ERR_FAIL);

    /* 5. Wrong image_origin in fw_info must fail */
    install_slot(TEST_SLOT_ID_APP_A, KEEL_FW_ID_APP, "demo_app", 0x08022000u);
    TEST_ASSERT(keel_boot_slot_inspect(TEST_SLOT_ID_APP_A, &info) == KEEL_ERR_FAIL);

    /* 6. Wrong fw_id for slot must fail */
    install_slot(TEST_SLOT_ID_APP_A, 99u, "wrong_app", 0x08004000u);
    TEST_ASSERT(keel_boot_slot_inspect(TEST_SLOT_ID_APP_A, &info) == KEEL_ERR_FAIL);

    /* 7. Unknown slot_id returns KEEL_ERR_NOT_FOUND */
    TEST_ASSERT(keel_boot_slot_inspect(9u, &info) == KEEL_ERR_NOT_FOUND);
}

static void test_reboot_to_dfu_and_invalid_slot_id(void)
{
    keel_boot_handoff_t handoff;
    keel_boot_token_t tok;
    uint32_t inherited_cause = 0u;
    uint32_t inherited_raw = 0u;

    /* 1. Valid DFU reboot writes consistent Tier-1 token + Tier-2 handoff */
    host_sim_retention_reset_all();
    g_trap.trap_hits = 0u;
    host_sim_set_boot_trap(boot_test_trap_cb, &g_trap);
    if (setjmp(g_trap.env) == 0)
    {
        keel_boot_reboot_to(0u, KEEL_BOOT_CMD_DFU, 0xCAFEBABEu);
        TEST_ASSERT(false);
    }
    TEST_ASSERT(g_trap.trap_hits == 1u);
    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_REBOOT);
    TEST_ASSERT(g_trap.last_ev.cmd == KEEL_BOOT_CMD_DFU);
    TEST_ASSERT(keel_boot_handoff_read(&handoff) == KEEL_OK);
    TEST_ASSERT(handoff.req_cmd == (uint16_t)KEEL_BOOT_CMD_DFU);
    TEST_ASSERT(handoff.cmd_arg == 0xCAFEBABEu);
    TEST_ASSERT(keel_boot_token_read(&tok));
    TEST_ASSERT(tok.mode == (uint8_t)KEEL_BOOT_TOKEN_MODE_DFU);
    TEST_ASSERT(tok.target_slot_id == 0u);

    /* 2. Out-of-range slot_id (> 15) must trigger fatal instead of silently truncating to 0 */
    g_trap.trap_hits = 0u;
    host_sim_set_boot_trap(boot_test_trap_cb, &g_trap);
    if (setjmp(g_trap.env) == 0)
    {
        keel_boot_reboot_to(16u, KEEL_BOOT_CMD_BOOT_TARGET, 0u);
        TEST_ASSERT(false);
    }
    TEST_ASSERT(g_trap.trap_hits == 1u);
    TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_FATAL);
    TEST_ASSERT(g_trap.last_ev.err == KEEL_ERR_INVALID_ARG);

    /* 3. keel_boot_inherit_reset() consumes handed-off flag exactly once */
    host_sim_retention_reset_all();
    host_sim_trigger_reset(KEEL_RESET_PIN);
    run_boot_once();
    TEST_ASSERT(keel_boot_inherit_reset(&inherited_cause, &inherited_raw));
    TEST_ASSERT((inherited_cause & KEEL_RESET_PIN) != 0u);
    TEST_ASSERT((inherited_raw & KEEL_RESET_PIN) != 0u);
    TEST_ASSERT(!keel_boot_inherit_reset(&inherited_cause, &inherited_raw));
}

int main(void)
{
    test_cold_por_handoff();
    test_homogenous_ab_dual_slot_ota();
    test_standby_fast_wakeup_with_poisoned_sram();
    test_fault_preserved_across_boot();
    test_unconfirmed_multi_slot_rollback();
    test_unconfirmed_primary_slot_triggers_fatal();
    test_forbid_boot_self_jump();
    test_reset_epoch_latch_and_idempotency();
    test_corrupt_primary_slot_triggers_fatal();
    test_shared_slot_validation_vectors_and_bounds();
    test_reboot_to_dfu_and_invalid_slot_id();
    (void)printf("Demo boot lifecycle tests passed.\n");
    return 0;
}
