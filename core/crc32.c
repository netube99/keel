#include "core/crc32.h"

uint32_t core_crc32_update(uint32_t crc, const uint8_t *data, size_t len)
{
    if (data == NULL)
    {
        return crc;
    }

    for (size_t i = 0u; i < len; i++)
    {
        crc ^= (uint32_t)data[i];
        for (uint32_t bit = 0u; bit < 8u; bit++)
        {
            uint32_t mask = (uint32_t)(0u - (crc & 1u));
            crc = (crc >> 1u) ^ (0xEDB88320u & mask);
        }
    }
    return crc;
}

uint32_t core_crc32(const uint8_t *data, size_t len)
{
    return ~core_crc32_update(CORE_CRC32_INIT, data, len);
}
