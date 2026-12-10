#include "core/crc.h"

uint32_t keel_crc32_update(uint32_t crc, const uint8_t *data, size_t len)
{
    if (data == NULL)
    {
        return crc;
    }

    for (size_t i = 0u; i < len; i++)
    {
        crc ^= (uint32_t)data[i];
        for (uint8_t bit = 0u; bit < 8u; bit++)
        {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1u) ^ (0xEDB88320u & mask);
        }
    }
    return crc;
}

uint32_t keel_crc32(const uint8_t *data, size_t len)
{
    return ~keel_crc32_update(KEEL_CRC32_INIT, data, len);
}
