#include "core/crc.h"
#include "core/err.h"
#include "drivers/demo_nor_flash.h"
#include "middleware/demo_telemetry.h"
#include "tests/keel/host_port.h"
#include "tests/keel/test_harness.h"

#include <stdio.h>
#include <string.h>

typedef struct
{
    uint8_t jedec[3];
    uint8_t sfdp[4];
    uint8_t mem[64];
    uint32_t busy_polls_left;
    keel_err_t forced_err;
} fake_nor_bus_t;

static keel_err_t fake_nor_cmd_read(void *ctx, uint8_t opcode, uint32_t addr, uint8_t addr_bytes,
                                    uint8_t dummy_cycles, uint8_t *rx, size_t rx_len,
                                    uint32_t timeout_ms)
{
    fake_nor_bus_t *bus = (fake_nor_bus_t *)ctx;

    KEEL_UNUSED(addr_bytes);
    KEEL_UNUSED(dummy_cycles);
    KEEL_UNUSED(timeout_ms);

    if (bus->forced_err != KEEL_OK)
    {
        return bus->forced_err;
    }
    if (opcode == 0x05u)
    {
        rx[0] = (bus->busy_polls_left > 0u) ? 0x01u : 0x00u;
        if (bus->busy_polls_left > 0u)
        {
            bus->busy_polls_left--;
        }
        return KEEL_OK;
    }
    if (opcode == 0x9Fu)
    {
        (void)memcpy(rx, bus->jedec, rx_len);
        return KEEL_OK;
    }
    if (opcode == 0x5Au)
    {
        (void)memcpy(rx, bus->sfdp, rx_len);
        return KEEL_OK;
    }
    if (opcode == 0x03u)
    {
        if ((addr >= sizeof(bus->mem)) || (rx_len > (sizeof(bus->mem) - addr)))
        {
            return KEEL_ERR_INVALID_ARG;
        }
        (void)memcpy(rx, &bus->mem[addr], rx_len);
        return KEEL_OK;
    }
    return KEEL_ERR_NOT_SUPPORTED;
}

static void test_nor_flash_driver(void)
{
    static const demo_nor_ops_t ops = {.cmd_read = fake_nor_cmd_read};
    fake_nor_bus_t bus = {
        .jedec = {0x1Cu, 0x70u, 0x18u}, /* EN25QH128A (16 MB) */
        .sfdp = {(uint8_t)'S', (uint8_t)'F', (uint8_t)'D', (uint8_t)'P'},
        .mem = {0x10u, 0x20u, 0x30u, 0x40u},
        .busy_polls_left = 3u,
        .forced_err = KEEL_OK,
    };
    demo_nor_flash_t dev;
    demo_nor_probe_info_t info;
    uint8_t read_buf[8] = {0u};

    host_time_set_fake_mode(true, 100u);

    TEST_ASSERT(demo_nor_flash_init(&dev, &ops, &bus) == KEEL_OK);
    TEST_ASSERT(demo_nor_flash_read(&dev, 0u, read_buf, sizeof(read_buf), 10u) == KEEL_ERR_STATE);

    /* WIP clears after 3 polls -> probe succeeds and reports 16 MB + valid SFDP + CRC32. */
    TEST_ASSERT(demo_nor_flash_probe(&dev, 10u, &info) == KEEL_OK);
    TEST_ASSERT(info.mfr_id == 0x1Cu);
    TEST_ASSERT(info.mem_type == 0x70u);
    TEST_ASSERT(info.cap_code == 0x18u);
    TEST_ASSERT(info.size_bytes == (16u * 1024u * 1024u));
    TEST_ASSERT(info.sfdp_valid);
    TEST_ASSERT(info.head_crc32 == keel_crc32(bus.mem, 16u));

    /* Read bounds checks (including uint32_t wrap safety). */
    TEST_ASSERT(demo_nor_flash_read(&dev, 0u, read_buf, 4u, 10u) == KEEL_OK);
    TEST_ASSERT(memcmp(read_buf, bus.mem, 4u) == 0);
    TEST_ASSERT(demo_nor_flash_read(&dev, info.size_bytes, read_buf, 1u, 10u) ==
                KEEL_ERR_INVALID_ARG);
    TEST_ASSERT(demo_nor_flash_read(&dev, 0xFFFFFFFCu, read_buf, 8u, 10u) == KEEL_ERR_INVALID_ARG);

    /* WIP timeout check. */
    bus.busy_polls_left = 100u;
    TEST_ASSERT(demo_nor_flash_probe(&dev, 5u, &info) == KEEL_ERR_TIMEOUT);

    /* Floating bus (0xFF) and invalid capacity code rejected as KEEL_ERR_IO. */
    bus.busy_polls_left = 0u;
    bus.jedec[0] = 0xFFu;
    bus.jedec[1] = 0xFFu;
    bus.jedec[2] = 0xFFu;
    TEST_ASSERT(demo_nor_flash_probe(&dev, 10u, &info) == KEEL_ERR_IO);

    bus.jedec[0] = 0x1Cu;
    bus.jedec[1] = 0x70u;
    bus.jedec[2] = 0x25u;
    TEST_ASSERT(demo_nor_flash_probe(&dev, 10u, &info) == KEEL_ERR_IO);

    /* Underlying bus error propagates cleanly. */
    bus.forced_err = KEEL_ERR_BUSY;
    TEST_ASSERT(demo_nor_flash_probe(&dev, 10u, &info) == KEEL_ERR_BUSY);

    host_time_set_fake_mode(false, 0u);
}

static bool test_lock_count_fn(void *ctx)
{
    uint32_t *count = (uint32_t *)ctx;
    (*count)++;
    return true;
}

static void test_unlock_count_fn(void *ctx)
{
    uint32_t *count = (uint32_t *)ctx;
    (*count)++;
}

static void test_telemetry_zone_a(void)
{
    demo_telemetry_t telem;
    demo_telemetry_snapshot_t snap;
    demo_telemetry_snapshot_t decoded;
    uint8_t frame[DEMO_TELEM_FRAME_SIZE] = {0u};
    uint32_t lock_ops = 0u;

    demo_telemetry_init(&telem, DEMO_TELEM_FLAG_DEEPSLEEP);
    demo_telemetry_set_lock(&telem, test_lock_count_fn, test_unlock_count_fn, &lock_ops);

    TEST_ASSERT(demo_telemetry_record(&telem, 285, 3305u, 1, 0u) == KEEL_OK);
    TEST_ASSERT(demo_telemetry_record(&telem, 312, 3298u, 2, DEMO_TELEM_FLAG_FAULT_SEEN) ==
                KEEL_OK);
    TEST_ASSERT(demo_telemetry_record(&telem, 270, 3310u, 3, 0u) == KEEL_OK);

    TEST_ASSERT(demo_telemetry_snapshot(&telem, &snap, frame, sizeof(frame)) == KEEL_OK);
    TEST_ASSERT(snap.sample_count == 3u);
    TEST_ASSERT(snap.min_temp_deci_c == 270);
    TEST_ASSERT(snap.max_temp_deci_c == 312);
    TEST_ASSERT(snap.last_temp_deci_c == 270);
    TEST_ASSERT(snap.last_vdd_mv == 3310u);
    TEST_ASSERT(snap.extra_metric == 3);
    TEST_ASSERT(snap.flags == (DEMO_TELEM_FLAG_DEEPSLEEP | DEMO_TELEM_FLAG_FAULT_SEEN));
    TEST_ASSERT(lock_ops == 8u); /* 4 lock + 4 unlock */

    /* Wire frame round-trip and bit-flip CRC detection. */
    TEST_ASSERT(demo_telemetry_decode_frame(frame, sizeof(frame), &decoded) == KEEL_OK);
    TEST_ASSERT(decoded.sample_count == 3u);
    TEST_ASSERT(decoded.last_temp_deci_c == 270);
    TEST_ASSERT(decoded.last_vdd_mv == 3310u);
    TEST_ASSERT(decoded.extra_metric == 3);
    TEST_ASSERT(decoded.flags == snap.flags);

    frame[5] ^= 0x01u;
    TEST_ASSERT(demo_telemetry_decode_frame(frame, sizeof(frame), &decoded) == KEEL_ERR_CRC);
}

int main(void)
{
    test_nor_flash_driver();
    test_telemetry_zone_a();
    (void)printf("All demo Zone A driver & middleware tests passed.\n");
    return 0;
}
