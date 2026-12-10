# AGENTS.md — AI & Contributor Baseline

## 0. Project Charter & Convergence Discipline (核心定位与收敛铁律)

`keel` is strictly a **disciplined software engineering management system** for embedded projects. It provides **only two things**:
1. A **minimal, generic code-organization skeleton** (layered DAG, build/target isolation, hardware/OS boundaries).
2. A **standardized build, debug, and automated verification toolchain** (`CMake`, presets, formatting, `clang-tidy`, DAG boundary checks, host tests).

**Guiding Philosophy — Restrained, Practical, Disciplined (核心思想：克制、务实、规范)**:
- **Restrained (克制)**: Use the smallest necessary mechanism; rely on compiler, linker, and CMake physics over speculative abstractions or framework bloat.
- **Practical (务实)**: Solve real embedded failure modes only; prefer compile-time static guarantees over runtime complexity.
- **Disciplined (规范)**: Enforce architectural boundaries and quality through machine-verifiable gates rather than prose alone.

Everything outside these two responsibilities is **out of scope**:
- **No Specialized Design**: Keep primitives minimal; never expand them into general-purpose frameworks, add speculative hooks/policies, support uncompiled ISAs/features, or bypass safety/ABI wrappers for premature micro-optimizations.
- **Reproducible Defects Only**: Change code only to fix a reproducible compile/link error, UB, overflow, race/deadlock, broken runtime contract, or verification-gate violation. Concluding *"No blocking defects; keep current code as-is"* is valid and preferred.
- **Deletion & Consolidation First**: Prefer deleting dead code and deduplicating logic over adding abstractions. Never hide reverted/obsolete behavior behind default-off `#if` switches or unused shims.
- **Explicit Anti-Goals**: No global `hal/` layer; no lint-exempt `generated/` backdoors inside `bsp/`; no emulated/QEMU reference boards; no generic OTA/image-packing scripts; no ceremonial governance doc sprawl.

## 1. Core Invariants

1. **Explicit `keel_*` vs `demo_*` vs Product Boundaries**:
   - All `keel` core infrastructure APIs, macros, and base BSP/OSAL porting contracts use the `keel_*` / `KEEL_*` prefix (`core/*`, `bsp/keel_bsp.h`, `bsp/keel_boot.h`, `core/keel_osal_port.h`).
   - All reference exemplars (`targets/demo_*`, `drivers/demo_*`, `middleware/demo_*`, `bsp/demo_*.h`, `bsp/boards/demo_*`, `bsp/mcu/demo_*`, `tests/test_demo_*`) carry the `demo_` prefix, remain permanent CI references, and are strictly isolated via the multi-target build system. Non-`demo_*` code must **never** include any `demo_*` header (enforced by `tools/check.py arch`), and `keel` infrastructure must never adapt to demo-only concepts.
2. **Architecture & Boundaries**: Follow [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Keep `third_party/` strictly read-only; keep `core/`, `drivers/`, and portable `middleware/` free of vendor SDK, RTOS, or board/MCU headers; keep `drivers/` passive (`*_ops_t`). Enforce horizontal & vertical isolation across `targets/<name>/` via `target.cmake`.
3. **Coding Standard**: Follow ISO **C17** (`CMAKE_C_EXTENSIONS OFF`) and **BARR-C:2018** in [docs/CODING_STYLE.md](docs/CODING_STYLE.md).
4. **BSP / MCU Changes**: Before modifying or adding anything under `bsp/`, read [bsp/AGENTS.md](bsp/AGENTS.md).
5. **Runtime, RTOS & Multi-Firmware Contracts**:
   - **Static Allocation Only**: Zero dynamic heap (`xTaskCreateStatic` / `xQueueCreateStatic`); serialize RTOS logging via `keel_log_set_lock()`; use `keel_log_enter_panic_mode()` + `keel_bsp_emergency_write()` on fatal paths.
   - **Host Testability**: Keep `keel_target_run(max_cycles)` (`core/entry.h`) runnable on `host_sim` (scope POSIX host exit with `#ifdef KEEL_FREERTOS_PORT_POSIX` using `vTaskEndScheduler()` + `vTaskDelete(NULL)`).
   - **Append-Only Boot ABI**: Keep Boot baremetal-only; never alter existing field offsets in `core/boot_handoff.h` or `core/fw_info.h` (query via `struct_size` / `KEEL_*_HAS_FIELD()`, derive `boot_caps` from compile-time `BOOT_FEAT_*`, keep ABI golden-byte host tests green). Address physical executable slots by unique `SLOT_ID` while allowing `FW_ID` to repeat for homogenous A/B OTA.
6. **Code First**: Read existing code in the relevant layer (`core/`, `drivers/`, `middleware/`, `targets/`, `bsp/`, `tests/`) before introducing new files or patterns.

## 2. Mandatory Verification

- **Pre-completion gate**: `python3 tools/check.py ci` (format + DAG & `demo_*` isolation boundaries + parallel `clang-tidy` + `-DENABLE_WERROR=ON` build & host/ctest matrix from `CMakePresets.json`).
- **Fast inner loop**: `python3 tools/check.py arch` (<100 ms) or `python3 tools/check.py lint --preset <name>`.
