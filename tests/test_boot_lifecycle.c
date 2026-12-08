#include "bsp/bsp.h"
#include "bsp/bsp_boot.h"
#include "core/boot_handoff.h"
#include "core/entry.h"
#include "core/fw_info.h"
#include "core/types.h"
#include "host_port.h"

#include <setjmp.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BOOT_TEST_ASSERT(cond)                                                              \
    do                                                                                      \
    {                                                                                       \
        if (!(cond))                                                                        \
        {                                                                                   \
            (void)fprintf(stderr, "BOOT_TEST_ASSERT failed: %s (%s:%d)\n", #cond, __FILE__, \
                          __LINE__);                                                        \
            abort();                                                                        \
        }                                                                                   \
    } while (0)

#define TEST_FW_ID_APP2 3u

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

    BOOT_TEST_ASSERT(t != NULL);
    BOOT_TEST_ASSERT(ev != NULL);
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
        BOOT_TEST_ASSERT(false); /* Boot must jump or fatal, never return */
    }
    BOOT_TEST_ASSERT(g_trap.trap_hits == 1u);
}

static void install_slot(uint16_t fw_id, const char *name, uint32_t origin)
{
    fw_info_t info;

    (void)memset(&info, 0, sizeof(info));
    info.magic = FW_INFO_MAGIC;
    info.struct_version = FW_INFO_STRUCT_VERSION;
    info.struct_size = (uint16_t)sizeof(fw_info_t);
    info.fw_id = fw_id;
    info.abi_major = FW_INFO_ABI_MAJOR;
    info.abi_minor = FW_INFO_ABI_MINOR;
    info.image_origin = origin;
    info.ver_major = 1u;
    info.ver_minor = 0u;
    info.ver_patch = 0u;
    (void)memcpy(info.target, name, strlen(name) + 1u);
    host_sim_set_slot_image(fw_id, true, &info);
}

static void test_cold_por_handoff(void)
{
    boot_handoff_t handoff;

    host_sim_retention_reset_all();
    host_sim_trigger_reset(BOOT_RESET_POR);

    run_boot_once();

    BOOT_TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
    BOOT_TEST_ASSERT(g_trap.last_ev.target_fw_id == FW_ID_APP);

    BOOT_TEST_ASSERT(bsp_boot_handoff_read(&handoff) == KEEL_OK);
    BOOT_TEST_ASSERT((handoff.flags & BOOT_HANDOFF_FLAG_HANDED_OFF) != 0u);
    BOOT_TEST_ASSERT((handoff.reset_cause & BOOT_RESET_POR) != 0u);
    BOOT_TEST_ASSERT(handoff.active_fw_id == FW_ID_APP);
    BOOT_TEST_ASSERT(handoff.boot_ver_major == 1u);
    BOOT_TEST_ASSERT((handoff.boot_caps & BOOT_CAP_MULTI_SLOT) != 0u);
    BOOT_TEST_ASSERT((handoff.boot_caps & BOOT_CAP_FAST_WAKEUP) != 0u);
    BOOT_TEST_ASSERT((handoff.boot_caps & BOOT_CAP_ROLLBACK) != 0u);
}

static void test_standby_fast_wakeup_with_poisoned_sram(void)
{
    boot_handoff_t handoff;
    boot_token_t wake_tok = {
        .target_fw_id = (uint8_t)TEST_FW_ID_APP2,
        .mode = (uint8_t)BOOT_TOKEN_MODE_STANDBY_FAST,
        .attempts = 0u,
        .flags = BOOT_TOKEN_FLAG_CONFIRMED,
    };

    host_sim_retention_reset_all();
    install_slot(TEST_FW_ID_APP2, "app2", 0x08020000u);

    /* App2 writes Tier-1 token before entering Standby; Standby poisons all SRAM with 0xA5 */
    BOOT_TEST_ASSERT(bsp_boot_token_write(&wake_tok) == KEEL_OK);
    host_sim_trigger_reset(BOOT_RESET_STANDBY);
    BOOT_TEST_ASSERT(bsp_boot_handoff_read(&handoff) == KEEL_ERR_NOT_FOUND);

    run_boot_once();

    BOOT_TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
    BOOT_TEST_ASSERT(g_trap.last_ev.target_fw_id == TEST_FW_ID_APP2);

    BOOT_TEST_ASSERT(bsp_boot_handoff_read(&handoff) == KEEL_OK);
    BOOT_TEST_ASSERT((handoff.reset_cause & BOOT_RESET_STANDBY) != 0u);
    BOOT_TEST_ASSERT(handoff.active_fw_id == TEST_FW_ID_APP2);
}

static void test_fault_preserved_across_boot(void)
{
    bsp_fault_info_t injected = {
        .type = BSP_FAULT_EXCEPTION,
        .owner_fw_id = FW_ID_APP,
        .pc = 0x08005555u,
        .ra = 0x08004444u,
        .sp = 0x20001000u,
        .status = 0x01000000u,
        .aux = {0u, 0u, 0u, 0u},
        .aux_desc = NULL,
        .err = KEEL_ERR_FAIL,
    };
    bsp_fault_info_t readback;

    host_sim_retention_reset_all();
    host_sim_inject_fault(&injected);
    host_sim_trigger_reset(BOOT_RESET_SW);

    run_boot_once();
    BOOT_TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);

    /* Boot MUST NOT clear RAM_FAULT; App must still retrieve its own crash record */
    BOOT_TEST_ASSERT(bsp_last_fault(&readback));
    BOOT_TEST_ASSERT(readback.type == BSP_FAULT_EXCEPTION);
    BOOT_TEST_ASSERT(readback.owner_fw_id == FW_ID_APP);
    BOOT_TEST_ASSERT(readback.pc == 0x08005555u);
    BOOT_TEST_ASSERT(!bsp_last_fault(&readback));
}

static void test_unconfirmed_multi_app_rollback(void)
{
    boot_token_t switch_tok = {
        .target_fw_id = (uint8_t)TEST_FW_ID_APP2,
        .mode = (uint8_t)BOOT_TOKEN_MODE_BOOT_TARGET,
        .attempts = 0u,
        .flags = 0u,
    };

    host_sim_retention_reset_all();
    install_slot(TEST_FW_ID_APP2, "app2", 0x08020000u);
    BOOT_TEST_ASSERT(bsp_boot_token_write(&switch_tok) == KEEL_OK);

    /* 3 consecutive resets without App2 calling bsp_boot_confirm_image() */
    for (uint32_t i = 0u; i < 3u; i++)
    {
        host_sim_trigger_reset(BOOT_RESET_WDT);
        run_boot_once();
        BOOT_TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
        BOOT_TEST_ASSERT(g_trap.last_ev.target_fw_id == TEST_FW_ID_APP2);
    }

    /* 4th reset triggers automatic rollback to primary FW_ID_APP */
    host_sim_trigger_reset(BOOT_RESET_WDT);
    run_boot_once();
    BOOT_TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_JUMP);
    BOOT_TEST_ASSERT(g_trap.last_ev.target_fw_id == FW_ID_APP);
}

static void test_corrupt_primary_slot_triggers_fatal(void)
{
    host_sim_retention_reset_all();
    host_sim_set_slot_image(FW_ID_APP, false, NULL);
    host_sim_trigger_reset(BOOT_RESET_POR);

    run_boot_once();
    BOOT_TEST_ASSERT(g_trap.last_ev.kind == HOST_BOOT_TRAP_FATAL);
    BOOT_TEST_ASSERT(g_trap.last_ev.err == KEEL_ERR_FAIL);
}

int main(void)
{
    test_cold_por_handoff();
    test_standby_fast_wakeup_with_poisoned_sram();
    test_fault_preserved_across_boot();
    test_unconfirmed_multi_app_rollback();
    test_corrupt_primary_slot_triggers_fatal();
    (void)printf("Boot lifecycle tests passed.\n");
    return 0;
}
