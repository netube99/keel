#ifndef CORE_CRC32_H
#define CORE_CRC32_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define CORE_CRC32_INIT 0xFFFFFFFFu

/**
 * @brief Update an IEEE 802.3 CRC32 accumulator over @p data.
 *        Initialize with CORE_CRC32_INIT and finalize by bitwise inversion (~crc).
 */
uint32_t core_crc32_update(uint32_t crc, const uint8_t *data, size_t len);

/**
 * @brief Compute finalized IEEE 802.3 CRC32 over a contiguous buffer.
 */
uint32_t core_crc32(const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* CORE_CRC32_H */
