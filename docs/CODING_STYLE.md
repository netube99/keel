# Coding Style (ISO C17 / BARR-C:2018)

All project-owned C/H code follows **ISO C17** (`CMAKE_C_EXTENSIONS OFF`) and **BARR-C:2018**, enforced by `cmake/warnings.cmake`, `.clang-format`, `.clang-tidy`, and `python3 tools/check.py`.

## 1. Headers & C/C++ Compatibility

- Include guards: `#ifndef <LAYER>_<FILE>_H` / `#define <LAYER>_<FILE>_H` / `#endif /* <LAYER>_<FILE>_H */`.
- Wrap public header declarations in `#ifdef __cplusplus extern "C" { ... } #endif`. Never switch struct member types to C++ templates (e.g., `std::atomic`) inside `extern "C"` structs; keep ABI layout identical across C17 and C++17.
- Preserve explicit include order (`SortIncludes: Never`) using repo-root paths (`#include "core/err.h"`), except target-scoped board/MCU/RTOS headers (see Architecture §1).

## 2. Naming, Types & Formatting

- Prefix core infrastructure symbols with `keel_` / `KEEL_` (and optional upstream exemplars with `demo_` / `DEMO_`).
- Use fixed-width types (`uint8_t`, `int16_t`, `uint32_t`, `size_t`, `bool`) for hardware, protocol, and binary records; suffix unsigned bitmasks and shifts with `u` (`0u`, `1u << 5u`).
- Allman braces, 4-space indent, LF line endings, 100-column limit; always brace `if`/`else`/`for`/`while`/`do` bodies.
- Initialize scalars, pointers, and small control structs at declaration; out-parameter structs and larger stack buffers may be populated by their writer APIs to avoid redundant zeroing on small cores and preserve `-Wuninitialized` diagnostics. Mark file-private functions/state `static` and read-only data `const`.
- Use compiler macros in `core/types.h` (`KEEL_STATIC_ASSERT`, `KEEL_WEAK`, `KEEL_SECTION`, pointer-decay-safe `KEEL_ARRAY_SIZE` in C17 and C++17) instead of raw attributes or uncompiled substantive compiler `#elif` branches; unavoidable `format`/`naked` attributes stay localized with a reason comment where non-obvious.

| Entity | Convention | Example |
| :--- | :--- | :--- |
| Functions & locals | `lower_case` | `keel_ringbuf_push`, `elapsed_ms` |
| File/global variables | `g_` + `lower_case` | `g_fw_info` |
| `typedef` / `struct` / `enum` | `lower_case_t` | `keel_err_t`, `keel_ringbuf_t` |
| Macros & enum constants | `UPPER_CASE` | `KEEL_OK`, `KEEL_ERR_FULL` |

## 3. Pragmatic Embedded Reliability

1. **Bounded Hardware Polling**: Once the timebase is running, every hardware flag wait must use wrap-safe unsigned tick subtraction (`(now - start) >= timeout_ms`) returning `KEEL_ERR_TIMEOUT`. Clock bring-up before the timebase is ready uses a bounded poll count instead.
2. **Zero Heap, Zero Recursion & 32-Bit Arithmetic Discipline**: Never allocate dynamically or recurse in firmware. Avoid `uint64_t` division/modulo in core runtime paths (logging, tick conversion) so small cores without hardware dividers (e.g., Cortex-M0+) never link 64-bit software division (`__aeabi_uldivmod`).
3. **Clear Error Contracts Over Defensive Clutter**: Return `keel_err_t` at untrusted external/I/O boundaries — external frames, peripheral/sensor status, Flash/cross-reset storage, external arguments, resource saturation (`KEEL_ERR_FULL` vs `KEEL_ERR_NO_MEM`), and timeouts. Enforce internal programmer invariants (non-null internal contracts, unreachable states, invalid call context) via cycle-0 link-time `KEEL_ASSERT()` rather than repeating null-pointer checks on every byte in ISR hot paths. Reserve `KEEL_NODISCARD` for APIs where ignoring failure causes silent state corruption; never add `if (fn()) {}` suppression macros.

## 4. Lint Deviations

Global warning or lint suppressions that mask real defects are forbidden. Unavoidable hardware/ABI symbol deviations require a localized reason comment:

```c
/* Reason: fixed hardware vector / ABI symbol name */
/* NOLINT(readability-identifier-naming) */
```
