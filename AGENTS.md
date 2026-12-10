# AGENTS.md — AI & Contributor Baseline

## 0. Project Charter & Convergence Discipline (核心定位与收敛铁律)

`keel` is strictly a **disciplined software engineering management system** for embedded projects. It provides **only two things**:
1. A **minimal, generic code-organization skeleton** (layered DAG, build/target isolation, hardware/OS boundaries).
2. A **standardized build, debug, and automated verification toolchain** (`CMake`, presets, formatting, `clang-tidy`, DAG boundary checks, host tests).

Everything outside these two responsibilities is **out of scope**:
- **No Specialized Design**: Keep primitives minimal; never expand them into general-purpose frameworks, add speculative hooks/policies, support uncompiled ISAs/features, or bypass safety/ABI wrappers for premature micro-optimizations.
- **Reproducible Defects Only**: Change code only to fix a reproducible compile/link error, UB, overflow, race/deadlock, broken runtime contract, or verification-gate violation. Concluding *"No blocking defects; keep current code as-is"* is valid and preferred.
- **Deletion & Consolidation First**: Prefer deleting dead code and deduplicating logic over adding abstractions. Never hide reverted/obsolete behavior behind default-off `#if` switches or unused shims.
- **Explicit Anti-Goals**: No global `hal/` layer; no lint-exempt `generated/` backdoors inside `bsp/`; no emulated/QEMU reference boards; no generic OTA/image-packing scripts; no ceremonial governance doc sprawl.

## 1. Core Invariants

1. **Architecture & Boundaries**: Follow [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Keep `third_party/` strictly read-only; keep `core/`, `drivers/`, and portable `middleware/` free of vendor SDK, RTOS, or board/MCU headers; keep `drivers/` passive (`*_ops_t`). Enforce horizontal & vertical isolation across `targets/<name>/` via `target.cmake`.
2. **Coding Standard**: Follow ISO **C17** (`CMAKE_C_EXTENSIONS OFF`) and **BARR-C:2018** in [docs/CODING_STYLE.md](docs/CODING_STYLE.md).
3. **BSP / MCU Changes**: Before modifying or adding anything under `bsp/`, read [bsp/AGENTS.md](bsp/AGENTS.md).
4. **Runtime, RTOS & Multi-Firmware Contracts**:
   - **Static Allocation Only**: Zero dynamic heap (`xTaskCreateStatic` / `xQueueCreateStatic`); serialize RTOS logging via `log_set_lock()`; use `log_enter_panic_mode()` + `bsp_emergency_write()` on fatal paths.
   - **Host Testability**: Keep `keel_target_run(max_cycles)` (`core/entry.h`) runnable on `host_sim*` (scope POSIX host exit with `#ifdef KEEL_FREERTOS_PORT_POSIX` using `vTaskEndScheduler()` + `vTaskDelete(NULL)`).
   - **Append-Only Boot ABI**: Keep Boot baremetal-only; never alter existing field offsets in `core/boot_handoff.h` or `core/fw_info.h` (query via `struct_size` / `*_HAS_FIELD()`, derive `boot_caps` from compile-time `BOOT_FEAT_*`, keep golden-byte tests in `tests/test_unit.c` green).
5. **Reference Naming**: Prefix all non-product reference boards, MCUs, and presets with `demo_` so exemplars stay separate from product targets. Keep `demo_*` directories as non-compiled porting references until a product no longer needs them.

## 2. Reference Patterns (Read Code First)

- Passive driver (`*_ops_t`): [drivers/led.h](drivers/led.h), [drivers/led.c](drivers/led.c)
- Static thread-safe middleware: [middleware/kv.h](middleware/kv.h), [middleware/kv.c](middleware/kv.c)
- Board CMake, SSOT memory map & host stubs: [bsp/boards/host_sim/board.cmake](bsp/boards/host_sim/board.cmake), [bsp/boards/host_sim/memory_map.cmake](bsp/boards/host_sim/memory_map.cmake), [bsp/boards/host_sim/board_core.c](bsp/boards/host_sim/board_core.c)
- Multi-firmware targets & ABI: [targets/boot/target.cmake](targets/boot/target.cmake), [targets/app/target.cmake](targets/app/target.cmake), [core/boot_handoff.h](core/boot_handoff.h)
- Host unit & lifecycle tests: [tests/test_unit.c](tests/test_unit.c), [tests/test_boot_lifecycle.c](tests/test_boot_lifecycle.c)

## 3. Mandatory Verification

- **Pre-completion gate**: `python3 tools/check.py ci` (format + DAG boundaries + parallel `clang-tidy` + `-DENABLE_WERROR=ON` build & host/ctest matrix from `CMakePresets.json`).
- **Fast inner loop**: `python3 tools/check.py arch` (<100 ms) or `python3 tools/check.py lint --preset <name>`.
