#include "drivers/demo_nor_flash.h"

#include "core/crc.h"
#include "core/port.h"

#include <string.h>

#define DEMO_NOR_CMD_READ_DATA 0x03u
#define DEMO_NOR_CMD_READ_SR1 0x05u
#define DEMO_NOR_CMD_READ_SFDP 0x5Au
#define DEMO_NOR_CMD_READ_JEDEC_ID 0x9Fu

#define DEMO_NOR_SR1_WIP_MASK 0x01u
#define DEMO_NOR_MIN_CAP_CODE 0x10u /* 64 KB */
#define DEMO_NOR_MAX_CAP_CODE 0x1Eu /* 1 GB (keeps 1u << cap_code within uint32_t) */
#define DEMO_NOR_SFDP_DUMMY_CYCLES 8u
#define DEMO_NOR_HEAD_SAMPLE_LEN 16u

static keel_err_t demo_nor_wait_ready(const demo_nor_flash_t *dev, uint32_t timeout_ms)
{
    uint32_t start_ms = keel_tick_ms();

    for (;;)
    {
        uint8_t sr1 = 0u;
        keel_err_t err = dev->ops->cmd_read(dev->ctx, DEMO_NOR_CMD_READ_SR1, 0u, 0u, 0u, &sr1,
                                            sizeof(sr1), timeout_ms);
        if (err != KEEL_OK)
        {
            return err;
        }
        if ((sr1 & DEMO_NOR_SR1_WIP_MASK) == 0u)
        {
            return KEEL_OK;
        }
        if (keel_tick_elapsed(start_ms, timeout_ms))
        {
            return KEEL_ERR_TIMEOUT;
        }
        keel_delay_ms(1u);
    }
}

keel_err_t demo_nor_flash_init(demo_nor_flash_t *dev, const demo_nor_ops_t *ops, void *ctx)
{
    if ((dev == NULL) || (ops == NULL) || (ops->cmd_read == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    (void)memset(dev, 0, sizeof(*dev));
    dev->ops = ops;
    dev->ctx = ctx;
    return KEEL_OK;
}

keel_err_t demo_nor_flash_probe(demo_nor_flash_t *dev, uint32_t timeout_ms,
                                demo_nor_probe_info_t *out_info)
{
    uint8_t jedec[3] = {0u, 0u, 0u};
    uint8_t sfdp[4] = {0u, 0u, 0u, 0u};
    uint8_t head[DEMO_NOR_HEAD_SAMPLE_LEN] = {0u};
    keel_err_t err = KEEL_OK;
    bool sfdp_ok = false;

    if ((dev == NULL) || (dev->ops == NULL) || (dev->ops->cmd_read == NULL))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    err = demo_nor_wait_ready(dev, timeout_ms);
    if (err != KEEL_OK)
    {
        return err;
    }

    err = dev->ops->cmd_read(dev->ctx, DEMO_NOR_CMD_READ_JEDEC_ID, 0u, 0u, 0u, jedec, sizeof(jedec),
                             timeout_ms);
    if (err != KEEL_OK)
    {
        return err;
    }

    if (((jedec[0] == 0x00u) && (jedec[1] == 0x00u) && (jedec[2] == 0x00u)) ||
        ((jedec[0] == 0xFFu) && (jedec[1] == 0xFFu) && (jedec[2] == 0xFFu)) ||
        (jedec[2] < DEMO_NOR_MIN_CAP_CODE) || (jedec[2] > DEMO_NOR_MAX_CAP_CODE))
    {
        return KEEL_ERR_IO;
    }

    dev->mfr_id = jedec[0];
    dev->mem_type = jedec[1];
    dev->cap_code = jedec[2];
    dev->size_bytes = 1u << (uint32_t)jedec[2];
    dev->probed = true;

    err = dev->ops->cmd_read(dev->ctx, DEMO_NOR_CMD_READ_SFDP, 0u, 3u, DEMO_NOR_SFDP_DUMMY_CYCLES,
                             sfdp, sizeof(sfdp), timeout_ms);
    if (err == KEEL_OK)
    {
        sfdp_ok = (sfdp[0] == (uint8_t)'S') && (sfdp[1] == (uint8_t)'F') &&
                  (sfdp[2] == (uint8_t)'D') && (sfdp[3] == (uint8_t)'P');
    }

    err = demo_nor_flash_read(dev, 0u, head, sizeof(head), timeout_ms);
    if (err != KEEL_OK)
    {
        return err;
    }

    if (out_info != NULL)
    {
        out_info->mfr_id = dev->mfr_id;
        out_info->mem_type = dev->mem_type;
        out_info->cap_code = dev->cap_code;
        out_info->size_bytes = dev->size_bytes;
        out_info->head_crc32 = keel_crc32(head, sizeof(head));
        out_info->sfdp_valid = sfdp_ok;
    }
    return KEEL_OK;
}

keel_err_t demo_nor_flash_read(const demo_nor_flash_t *dev, uint32_t addr, uint8_t *out_buf,
                               size_t len, uint32_t timeout_ms)
{
    if ((dev == NULL) || (dev->ops == NULL) || (dev->ops->cmd_read == NULL) || (out_buf == NULL) ||
        (len == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }
    if (!dev->probed)
    {
        return KEEL_ERR_STATE;
    }
    if ((addr > dev->size_bytes) || (len > (size_t)(dev->size_bytes - addr)))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    return dev->ops->cmd_read(dev->ctx, DEMO_NOR_CMD_READ_DATA, addr, 3u, 0u, out_buf, len,
                              timeout_ms);
}
