#include "bsp/keel_bsp.h"
#include "core/assert.h"
#include "core/crc.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/port.h"
#include "core/reset.h"
#include "core/ringbuf.h"
#include "core/types.h"
#include "tests/keel/test_harness.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
static_assert(sizeof(keel_fw_info_t) == 64, "keel_fw_info_t must remain exactly 64 bytes");
static_assert(std::is_standard_layout_v<keel_bsp_fault_info_t>,
              "keel_bsp_fault_info_t must stay C/C++ standard-layout compatible");
static_assert(std::is_standard_layout_v<keel_ringbuf_t> &&
                  std::is_trivially_copyable_v<keel_ringbuf_t>,
              "keel_ringbuf_t must stay plain C-compatible fields");
static_assert(sizeof(keel_ringbuf_t) == (sizeof(uint8_t *) + (3u * sizeof(std::size_t))),
              "keel_ringbuf_t layout must match C17");
static constexpr int k_array_probe[7] = {0, 1, 2, 3, 4, 5, 6};
static_assert(KEEL_ARRAY_SIZE(k_array_probe) == 7u, "KEEL_ARRAY_SIZE must count arrays in C++17");
int main()
{
    static const uint8_t vector[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    uint8_t storage[8] = {0}, payload[5] = {1u, 2u, 3u, 4u, 5u}, out[5] = {0}, byte = 0u;
    uint32_t crc = KEEL_CRC32_INIT;
    keel_ringbuf_t rb{};
    const keel_fw_info_t *info = keel_fw_info_get();
    static_assert(KEEL_ARRAY_SIZE(info->target) == 16u,
                  "KEEL_ARRAY_SIZE must stay unevaluated on member arrays in C++17");
    TEST_ASSERT((rb.buf == nullptr) && (rb.mask == 0u) && (rb.head == 0u) && (rb.tail == 0u));
    TEST_ASSERT(keel_ringbuf_init(&rb, storage, sizeof(storage)) == KEEL_OK);
    TEST_ASSERT(keel_ringbuf_write(&rb, payload, sizeof(payload)) == sizeof(payload));
    TEST_ASSERT(keel_ringbuf_read(&rb, out, sizeof(out)) == sizeof(out));
    TEST_ASSERT(std::memcmp(payload, out, sizeof(payload)) == 0);
    TEST_ASSERT((keel_ringbuf_push(&rb, 0x5Au) == KEEL_OK) &&
                (keel_ringbuf_pop(&rb, &byte) == KEEL_OK));
    TEST_ASSERT((byte == 0x5Au) && (keel_ringbuf_avail(&rb) == 0u));
    TEST_ASSERT(keel_crc32(vector, sizeof(vector)) == 0xCBF43926u);
    crc = keel_crc32_update(crc, vector, 4u);
    crc = keel_crc32_update(crc, &vector[4], 5u);
    TEST_ASSERT(~crc == 0xCBF43926u);
    TEST_ASSERT((info != nullptr) && (info->magic == KEEL_FW_INFO_MAGIC));
    TEST_ASSERT(
        (std::strcmp(keel_reset_cause_str(KEEL_RESET_BOR | KEEL_RESET_POR, nullptr), "BOR") == 0) &&
        (std::strcmp(keel_err_str(KEEL_ERR_FULL), "FULL") == 0));
    TEST_ASSERT(keel_tick_elapsed(keel_tick_ms(), 0u));
    KEEL_ASSERT(1);
    return 0;
}
