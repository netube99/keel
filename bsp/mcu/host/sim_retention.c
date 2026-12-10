#include "host_port.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HOST_SIM_MAX_SLOTS 8u
#define HOST_SIM_POISON_BYTE 0xA5u

typedef struct
{
    bool initialized;
    uint32_t bpr_raw;
    uint32_t bpr_inv;
    uint8_t ram_handoff[KEEL_BOOT_HANDOFF_MAX_SIZE];
    bool fault_valid;
    keel_bsp_fault_info_t fault_rec;
    uint32_t hw_reset_cause;
    bool hw_reset_latched;
    bool slot_valid[HOST_SIM_MAX_SLOTS];
    uint32_t slot_initial_sp[HOST_SIM_MAX_SLOTS];
    uint32_t slot_reset_handler[HOST_SIM_MAX_SLOTS];
    keel_fw_info_t slot_info[HOST_SIM_MAX_SLOTS];
    host_boot_trap_fn_t trap_fn;
    void *trap_ctx;
} host_sim_state_t;

static host_sim_state_t g_sim;
static uint32_t g_reset_epoch = 0u;

static void host_sim_ensure_init(void)
{
    if (g_sim.initialized)
    {
        return;
    }
    host_sim_retention_reset_all();
}

void host_sim_retention_reset_all(void)
{
    keel_fw_info_t default_app;

    (void)memset(&g_sim, 0, sizeof(g_sim));
    g_sim.initialized = true;
    g_reset_epoch++;
    (void)memset(g_sim.ram_handoff, HOST_SIM_POISON_BYTE, sizeof(g_sim.ram_handoff));
    g_sim.hw_reset_cause = KEEL_RESET_POR;
    g_sim.hw_reset_latched = false;

    /* Populate a valid default primary slot (slot 2) so host_sim_demo_boot validates & jumps */
    (void)memset(&default_app, 0, sizeof(default_app));
    default_app.magic = KEEL_FW_INFO_MAGIC;
    default_app.abi_major = KEEL_FW_INFO_ABI_MAJOR;
    default_app.struct_size = (uint16_t)sizeof(keel_fw_info_t);
    default_app.fw_id = KEEL_FW_ID_APP;
    default_app.image_origin = 0x08004000u;
    default_app.ver_major = 0u;
    default_app.ver_minor = 2u;
    default_app.ver_patch = 0u;
    (void)memcpy(default_app.target, "demo_app", 9u);
    (void)memcpy(default_app.board, "host_sim", 9u);
    (void)memcpy(default_app.board_rev, "1_0", 4u);
    g_sim.slot_valid[KEEL_FW_ID_APP] = true;
    g_sim.slot_initial_sp[KEEL_FW_ID_APP] = 0x20001000u;
    g_sim.slot_reset_handler[KEEL_FW_ID_APP] = default_app.image_origin + 0x201u;
    g_sim.slot_info[KEEL_FW_ID_APP] = default_app;
}

void host_sim_trigger_reset(uint32_t reset_cause)
{
    host_sim_ensure_init();

    if ((reset_cause & KEEL_RESET_POR) != 0u)
    {
        g_sim.bpr_raw = 0u;
        g_sim.bpr_inv = 0u;
        (void)memset(g_sim.ram_handoff, HOST_SIM_POISON_BYTE, sizeof(g_sim.ram_handoff));
        g_sim.fault_valid = false;
        (void)memset(&g_sim.fault_rec, 0, sizeof(g_sim.fault_rec));
    }
    else if ((reset_cause & KEEL_RESET_STANDBY) != 0u)
    {
        /* Standby powers down SRAM while preserving Tier-1 backup registers */
        (void)memset(g_sim.ram_handoff, HOST_SIM_POISON_BYTE, sizeof(g_sim.ram_handoff));
        g_sim.fault_valid = false;
        (void)memset(&g_sim.fault_rec, 0, sizeof(g_sim.fault_rec));
    }

    g_sim.hw_reset_cause = reset_cause;
    g_sim.hw_reset_latched = false;
    g_reset_epoch++;
}

void host_sim_set_slot_image(uint16_t slot_id, bool valid, const keel_fw_info_t *info)
{
    host_sim_ensure_init();
    if (slot_id >= HOST_SIM_MAX_SLOTS)
    {
        return;
    }

    g_sim.slot_valid[slot_id] = valid;
    if ((valid) && (info != NULL))
    {
        g_sim.slot_info[slot_id] = *info;
        g_sim.slot_initial_sp[slot_id] = 0x20001000u;
        g_sim.slot_reset_handler[slot_id] = info->image_origin + 0x201u;
    }
}

void host_sim_set_slot_vectors(uint16_t slot_id, uint32_t initial_sp, uint32_t reset_handler)
{
    host_sim_ensure_init();
    if (slot_id >= HOST_SIM_MAX_SLOTS)
    {
        return;
    }
    g_sim.slot_initial_sp[slot_id] = initial_sp;
    g_sim.slot_reset_handler[slot_id] = reset_handler;
}

void host_sim_inject_fault(const keel_bsp_fault_info_t *fault)
{
    host_sim_ensure_init();
    if (fault == NULL)
    {
        g_sim.fault_valid = false;
        return;
    }
    g_sim.fault_rec = *fault;
    g_sim.fault_valid = true;
}

void host_sim_set_boot_trap(host_boot_trap_fn_t fn, void *ctx)
{
    host_sim_ensure_init();
    g_sim.trap_fn = fn;
    g_sim.trap_ctx = ctx;
}

uint32_t host_sim_reset_epoch(void)
{
    host_sim_ensure_init();
    return g_reset_epoch;
}

uint32_t host_sim_latch_hw_reset(uint32_t *out_raw)
{
    uint32_t cause = 0u;

    host_sim_ensure_init();
    if (!g_sim.hw_reset_latched)
    {
        g_sim.hw_reset_latched = true;
        cause = g_sim.hw_reset_cause;
        g_sim.hw_reset_cause = KEEL_RESET_NONE;
    }
    if (out_raw != NULL)
    {
        *out_raw = cause;
    }
    return cause;
}

bool host_sim_handoff_read_raw(uint8_t *out_buf, size_t len)
{
    size_t copy_len = 0u;

    host_sim_ensure_init();
    if ((out_buf == NULL) || (len == 0u))
    {
        return false;
    }
    copy_len = (len < sizeof(g_sim.ram_handoff)) ? len : sizeof(g_sim.ram_handoff);
    (void)memcpy(out_buf, g_sim.ram_handoff, copy_len);
    return true;
}

void host_sim_handoff_write_raw(const uint8_t *buf, size_t len)
{
    size_t copy_len = 0u;

    host_sim_ensure_init();
    if ((buf == NULL) || (len == 0u))
    {
        return;
    }
    copy_len = (len < sizeof(g_sim.ram_handoff)) ? len : sizeof(g_sim.ram_handoff);
    (void)memcpy(g_sim.ram_handoff, buf, copy_len);
}

bool host_sim_bpr_read(uint32_t *out_raw, uint32_t *out_inv)
{
    host_sim_ensure_init();
    if ((out_raw == NULL) || (out_inv == NULL))
    {
        return false;
    }
    *out_raw = g_sim.bpr_raw;
    *out_inv = g_sim.bpr_inv;
    return true;
}

void host_sim_bpr_write(uint32_t raw, uint32_t raw_inv)
{
    host_sim_ensure_init();
    g_sim.bpr_raw = raw;
    g_sim.bpr_inv = raw_inv;
}

void host_sim_bpr_clear(void)
{
    host_sim_ensure_init();
    g_sim.bpr_raw = 0u;
    g_sim.bpr_inv = 0u;
}

bool host_sim_fault_read(keel_bsp_fault_info_t *out_info, bool clear_record)
{
    host_sim_ensure_init();
    if (!g_sim.fault_valid)
    {
        if (out_info != NULL)
        {
            (void)memset(out_info, 0, sizeof(*out_info));
            out_info->type = KEEL_BSP_FAULT_NONE;
            out_info->err = KEEL_OK;
        }
        return false;
    }

    if (out_info != NULL)
    {
        *out_info = g_sim.fault_rec;
    }
    if (clear_record)
    {
        g_sim.fault_valid = false;
    }
    return true;
}

bool host_sim_slot_read(uint16_t slot_id, uint32_t *out_initial_sp, uint32_t *out_reset_handler,
                        const uint8_t **out_fw_info_raw, size_t *out_fw_info_cap)
{
    host_sim_ensure_init();
    if ((slot_id >= HOST_SIM_MAX_SLOTS) || (!g_sim.slot_valid[slot_id]))
    {
        return false;
    }
    if (out_initial_sp != NULL)
    {
        *out_initial_sp = g_sim.slot_initial_sp[slot_id];
    }
    if (out_reset_handler != NULL)
    {
        *out_reset_handler = g_sim.slot_reset_handler[slot_id];
    }
    if (out_fw_info_raw != NULL)
    {
        *out_fw_info_raw = (const uint8_t *)&g_sim.slot_info[slot_id];
    }
    if (out_fw_info_cap != NULL)
    {
        *out_fw_info_cap = sizeof(g_sim.slot_info[slot_id]);
    }
    return true;
}

void host_sim_dispatch_trap(const host_boot_trap_event_t *ev)
{
    host_sim_ensure_init();
    if ((g_sim.trap_fn != NULL) && (ev != NULL))
    {
        g_sim.trap_fn(ev, g_sim.trap_ctx);
    }

    if ((ev != NULL) && (ev->kind == HOST_BOOT_TRAP_FATAL))
    {
        (void)fprintf(stderr, "FATAL: %s (%d)\n", keel_err_str(ev->err), (int)ev->err);
        exit(1);
    }

    if (ev != NULL)
    {
        (void)fprintf(stdout, "[host_sim] boot transition kind=%d target_slot_id=%u cmd=%u\n",
                      (int)ev->kind, (unsigned int)ev->target_slot_id, (unsigned int)ev->cmd);
        (void)fflush(stdout);
    }
    exit(0);
}
