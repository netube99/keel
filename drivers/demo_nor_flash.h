#ifndef DRIVERS_DEMO_NOR_FLASH_H
#define DRIVERS_DEMO_NOR_FLASH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Passive, OS- and SDK-free JEDEC SPI/QSPI NOR Flash driver (Zone A).
 *
 * Demonstrates keel's dependency-inversion pattern: the driver owns the off-chip
 * JEDEC/SFDP protocol state machine and timeouts, while `bsp/` injects the physical
 * bus transport (and any RTOS bus mutex) via `demo_nor_ops_t`.
 */
typedef struct
{
    keel_err_t (*cmd_read)(void *ctx, uint8_t opcode, uint32_t addr, uint8_t addr_bytes,
                           uint8_t dummy_cycles, uint8_t *rx, size_t rx_len, uint32_t timeout_ms);
} demo_nor_ops_t;

typedef struct
{
    const demo_nor_ops_t *ops;
    void *ctx;
    uint32_t size_bytes;
    uint8_t mfr_id;
    uint8_t mem_type;
    uint8_t cap_code;
    bool probed;
} demo_nor_flash_t;

typedef struct
{
    uint8_t mfr_id;
    uint8_t mem_type;
    uint8_t cap_code;
    uint32_t size_bytes;
    uint32_t head_crc32;
    bool sfdp_valid;
} demo_nor_probe_info_t;

KEEL_NODISCARD keel_err_t demo_nor_flash_init(demo_nor_flash_t *dev, const demo_nor_ops_t *ops,
                                              void *ctx);

/**
 * @brief Non-destructive self-test: wait WIP clear, read JEDEC ID, SFDP magic, and
 *        compute CRC32 of the first 16 bytes (zero erase/program cycles).
 */
KEEL_NODISCARD keel_err_t demo_nor_flash_probe(demo_nor_flash_t *dev, uint32_t timeout_ms,
                                               demo_nor_probe_info_t *out_info);

/** @brief Bounds-checked read from probed NOR Flash via opcode 0x03. */
KEEL_NODISCARD keel_err_t demo_nor_flash_read(const demo_nor_flash_t *dev, uint32_t addr,
                                              uint8_t *out_buf, size_t len, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* DRIVERS_DEMO_NOR_FLASH_H */
