#include "bsp/keel_boot.h"
#include "bsp/keel_bsp.h"
#include "core/assert.h"
#include "core/boot_handoff.h"
#include "core/crc.h"
#include "core/entry.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/osal.h"
#include "core/reset.h"
#include "core/ringbuf.h"
#include "core/types.h"

#include <cstdint>
#include <cstring>

int main()
{
    uint8_t storage[8] = {0};
    keel_ringbuf_t rb{};
    if (keel_ringbuf_init(&rb, storage, sizeof(storage)) != KEEL_OK)
    {
        return 1;
    }

    const uint8_t payload[3] = {1u, 2u, 3u};
    if (keel_ringbuf_write(&rb, payload, sizeof(payload)) != sizeof(payload))
    {
        return 2;
    }

    uint8_t out[3] = {0};
    if (keel_ringbuf_read(&rb, out, sizeof(out)) != sizeof(out))
    {
        return 3;
    }

    const keel_fw_info_t *info = keel_fw_info_get();
    if ((info == nullptr) || (info->magic != KEEL_FW_INFO_MAGIC))
    {
        return 4;
    }

    keel_boot_handoff_t handoff{};
    keel_boot_handoff_init(&handoff);
    keel_boot_handoff_seal(&handoff);
    if (!keel_boot_handoff_validate_raw(reinterpret_cast<const uint8_t *>(&handoff),
                                        sizeof(handoff), nullptr))
    {
        return 5;
    }

    KEEL_IGNORE_RESULT(keel_ringbuf_init(&rb, storage, sizeof(storage)));

    return (std::memcmp(payload, out, sizeof(payload)) == 0) ? 0 : 6;
}
