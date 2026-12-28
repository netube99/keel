#ifndef CORE_CRC_H
#define CORE_CRC_H
#include "core/types.h"
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
#define KEEL_CRC32_INIT 0xFFFFFFFFu
/* Bitwise IEEE 802.3 CRC32 (no table) for small metadata blocks; not a bulk hash. */
uint32_t keel_crc32_update(uint32_t crc, const uint8_t *data, size_t len);
uint32_t keel_crc32(const uint8_t *data, size_t len);
#ifdef __cplusplus
}
#endif
#endif /* CORE_CRC_H */
