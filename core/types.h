#ifndef CORE_TYPES_H
#define CORE_TYPES_H
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#if defined(__cplusplus)
#define KEEL_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
namespace keel
{
template <typename T, size_t N> char (&array_size_helper(const T (&)[N]))[N];
} // namespace keel
#define KEEL_ARRAY_SIZE(arr) sizeof(::keel::array_size_helper(arr))
#else
#define KEEL_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
/* Element count of a true array; pointer arguments fail to compile (ISO C17 pedantic-clean). */
#define KEEL_ARRAY_SIZE(arr)                                                                    \
    ((sizeof(arr) / sizeof((arr)[0])) +                                                         \
     ((size_t)0u * sizeof(struct {                                                              \
          int dummy;                                                                            \
          _Static_assert(!__builtin_types_compatible_p(__typeof__(arr), __typeof__(&(arr)[0])), \
                         "KEEL_ARRAY_SIZE requires an array");                                  \
      })))
#endif
KEEL_STATIC_ASSERT(CHAR_BIT == 8, "keel requires 8-bit char targets (CHAR_BIT == 8)");
#ifndef KEEL_UNUSED
#define KEEL_UNUSED(x) ((void)(x))
#endif
#if defined(__GNUC__) || defined(__clang__)
#define KEEL_USED __attribute__((used))
#define KEEL_WEAK __attribute__((weak))
#define KEEL_SECTION(sec) __attribute__((section(sec)))
#define KEEL_NODISCARD __attribute__((warn_unused_result))
#define KEEL_ALIGNED(n) __attribute__((aligned(n)))
/* load/store-only atomics for single-writer SPSC indices (no RMW, M0+ link-safe). */
#define KEEL_ATOMIC_LOAD_RELAXED(ptr) __atomic_load_n((ptr), __ATOMIC_RELAXED)
#define KEEL_ATOMIC_STORE_RELAXED(ptr, val) __atomic_store_n((ptr), (val), __ATOMIC_RELAXED)
#define KEEL_ATOMIC_LOAD_ACQ(ptr) __atomic_load_n((ptr), __ATOMIC_ACQUIRE)
#define KEEL_ATOMIC_STORE_REL(ptr, val) __atomic_store_n((ptr), (val), __ATOMIC_RELEASE)
#else
#error "Unsupported compiler: keel requires GCC or Clang"
#endif
#if defined(__cplusplus)
#define KEEL_NORETURN [[noreturn]]
#else
#define KEEL_NORETURN _Noreturn
#endif
#if defined(KEEL_ZONE_A) && defined(KEEL_USE_FREERTOS)
#error "Zone A code must not link RTOS targets or inherit KEEL_USE_FREERTOS"
#endif
#endif /* CORE_TYPES_H */
