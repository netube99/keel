#ifndef MIDDLEWARE_DEMO_KV_H
#define MIDDLEWARE_DEMO_KV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "core/err.h"
#include "core/osal.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define DEMO_KV_KEY_MAX_LEN 16u
#define DEMO_KV_VAL_MAX_LEN 16u

typedef struct
{
    char key[DEMO_KV_KEY_MAX_LEN];
    uint8_t val[DEMO_KV_VAL_MAX_LEN];
    uint8_t val_len;
    bool in_use;
} demo_kv_slot_t;

typedef struct
{
    demo_kv_slot_t *slots;
    size_t capacity;
    size_t count;
    keel_osal_mutex_t lock;
    bool initialized;
} demo_kv_store_t;

/**
 * @brief Initialize a statically allocated, thread-safe reference key-value store.
 * @note  Demo-only reference (isolated under demo_* prefix; never compiled into product targets).
 */
KEEL_NODISCARD keel_err_t demo_kv_store_init(demo_kv_store_t *store, demo_kv_slot_t *slots,
                                             size_t capacity);

/**
 * @brief Reset all entries in the store (keeps the store initialized).
 */
KEEL_NODISCARD keel_err_t demo_kv_store_clear(demo_kv_store_t *store);

/**
 * @brief Return the number of active entries currently stored.
 */
size_t demo_kv_store_count(demo_kv_store_t *store);

/**
 * @brief Insert or update a raw byte value for @p key.
 */
KEEL_NODISCARD keel_err_t demo_kv_set_bytes(demo_kv_store_t *store, const char *key,
                                            const void *data, size_t len);

/**
 * @brief Read a raw byte value for @p key.
 */
KEEL_NODISCARD keel_err_t demo_kv_get_bytes(demo_kv_store_t *store, const char *key, void *out_data,
                                            size_t max_len, size_t *out_len);

/**
 * @brief Insert or update a uint32_t value for @p key.
 */
KEEL_NODISCARD keel_err_t demo_kv_set_u32(demo_kv_store_t *store, const char *key, uint32_t value);

/**
 * @brief Read a uint32_t value for @p key.
 */
KEEL_NODISCARD keel_err_t demo_kv_get_u32(demo_kv_store_t *store, const char *key,
                                          uint32_t *out_value);

/**
 * @brief Atomically add @p delta to an existing uint32_t key (thread-safe RMW).
 */
KEEL_NODISCARD keel_err_t demo_kv_add_u32(demo_kv_store_t *store, const char *key, uint32_t delta,
                                          uint32_t *out_new_value);

/**
 * @brief Delete an entry by @p key.
 */
KEEL_NODISCARD keel_err_t demo_kv_delete(demo_kv_store_t *store, const char *key);

#ifdef __cplusplus
}
#endif

#endif /* MIDDLEWARE_DEMO_KV_H */
