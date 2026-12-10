# Coding Style (ISO C17 / BARR-C:2018)

All project-owned C/H code follows **ISO C17** (`CMAKE_C_EXTENSIONS OFF`) and **BARR-C:2018**, enforced automatically by `cmake/warnings.cmake`, `.clang-format`, `.clang-tidy`, and `python3 tools/check.py`.

## 1. Headers & Modules

- Include guard format: `#ifndef <MODULE>_<FILE>_H` / `#define <MODULE>_<FILE>_H` / `#endif /* <MODULE>_<FILE>_H */`.
- Public headers must wrap declarations in `#ifdef __cplusplus extern "C" { ... } #endif`.
- Preserve include order (`SortIncludes: Never`) and respect layer and `demo_*` whitelists checked by `python3 tools/check.py arch`.

## 2. Types, Naming & Style

- Prefix all `keel` core infrastructure APIs, types, and macros with `keel_` / `KEEL_`; prefix all non-product reference exemplars with `demo_` / `DEMO_`.
- Use fixed-width standard types (`uint8_t`, `int16_t`, `uint32_t`, `bool`, `size_t`) for hardware, ABI, and protocol data.
- Suffix unsigned bitmask/shift/comparison literals with `u` (`0u`, `1u << 5u`). Avoid implicit `float`/`double` promotions and exact float equality.
- Formatting: Allman braces, 4-space indent, LF endings, 100-column limit; always brace `if`/`else`/`for`/`while`/`do` bodies.
- Initialize local variables at declaration; mark module-internal symbols `static` and read-only data/pointers `const`.
- Prefer portability macros in `core/types.h` (`KEEL_NODISCARD`, `KEEL_STATIC_ASSERT`, `KEEL_WEAK`, etc.) over raw compiler extensions or attributes.

| Entity | Convention | Example |
| :--- | :--- | :--- |
| Functions & locals | `lower_case` | `keel_ringbuf_push`, `cycle_count` |
| File/global variables | `g_` + `lower_case` | `g_fw_info` |
| `typedef` / `struct` / `enum` | `lower_case_t` / `lower_case` | `keel_err_t`, `keel_ringbuf_t` |
| Macros & enum constants | `UPPER_CASE` | `KEEL_OK`, `DEMO_APP_TAG` |

## 3. Embedded Reliability

1. **Bounded Polling**: Every hardware flag wait must have a bounded timeout returning `KEEL_ERR_TIMEOUT` (wrap-safe unsigned tick subtraction).
2. **No Heap or Recursion**: Never allocate dynamically or recurse in firmware runtime paths.
3. **Checked Errors**: Handle every `KEEL_NODISCARD` return value (or explicitly discard best-effort calls with `KEEL_IGNORE_RESULT()`).

## 4. Deviations

Global suppression of warnings or lint checks is forbidden. Unavoidable low-level deviations (e.g., fixed ISR names, linker symbols, syscall stubs) require a localized comment explaining why:

```c
/* Reason: fixed hardware vector / ABI symbol name */
/* NOLINT(readability-identifier-naming) */
```
