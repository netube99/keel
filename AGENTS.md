# AGENTS.md — Engineering Constitution & Anti-Bloat Charter

## 0. Project Charter & Guiding Philosophy (核心定位与收敛铁律)

`keel` is strictly an **embedded firmware code-organization skeleton and build-verification toolchain** for 32-bit ISO C17 projects. It provides **only**:
1. **Layered Code Organization & Target Isolation**: Unidirectional `#include` DAG, passive `drivers/`, Two-Zone OS boundary, and target-owned `int main(void)`.
2. **Compiler, Linker & Gate Physics**: Target-scoped CMake, C-preprocessed native linker scripts, link-time zero-heap enforcement, crash blackbox persistence, and fast automated quality gates.

**Guiding Philosophy — Restrained, Practical, Disciplined (克制、务实、规范)**:
- **Restrained (克制)**: Keep the entire core small enough for one firmware engineer to read end-to-end in 30 minutes. Rely on C compiler, GNU `ld`, and CMake target-visibility physics over custom frameworks or DSLs.
- **Practical (务实)**: Solve real production MCU failure modes only (silent heap-stack collision, lost WFI wakeups, lost HardFault context, SDK lock-in); prefer compile/link-time static failures over runtime glue.
- **Disciplined (规范)**: Enforce every boundary and complexity ceiling via deterministic machine gates (`tools/check.py`).

## 1. Hard Complexity & SLOC Budgets (量化心智与体积红线)

Infrastructure bloat is treated as a build failure. `tools/check.py arch` enforces **SLOC** (non-blank, non-comment logical lines; paired with `clang-format --Werror`) with **Soft Warn / Hard Fail** thresholds plus structural file-count ceilings:
- `core/*.[ch]` <= **1,000 SLOC** (warn 900; `core/*.h` <= **10**)
- `CMakeLists.txt` <= **300 SLOC** (warn 260) and `cmake/*.cmake` <= **320 SLOC** (warn 280; `cmake/*.cmake` <= **5**)
- `tools/check.py` <= **650 SLOC** (warn 600)
- `bsp_infra` (`bsp/keel_*.h`, `bsp/mcu/common/`, `bsp/rtos/freertos/`) <= **1,250 SLOC** (warn 1,050; `bsp/keel_*.h` <= **2**)
- Total `keel` infrastructure excluding `tests/keel/` (`keel_infra`) <= **3,500 SLOC** (warn 3,100; `tests/keel/` is reported for observability without a hard cap so regression tests are never penalized; product code in `drivers/`, `middleware/`, `targets/`, `bsp/bsp_*.h`, `bsp/boards/`, `bsp/mcu/<mcu>/`, `tests/product/`, and product `tools/` is uncapped downstream; upstream CI enforces zero non-`demo_*` product-zone files via `tools/check.py arch --upstream`)

**One-In-One-Out Rule**: Never raise budget ceilings to accommodate growth. Treat Soft Warn as a review trigger to delete dead code or consolidate redundant logic—never delete comments, blank lines, or tests to game line counts.

## 2. Explicit Anti-Goals (刚性负面清单)

1. **No Global `hal/` Layer**: Reusable `drivers/` stay passive via injected `*_ops_t` callbacks; `bsp/` talks directly to vendor SDKs.
2. **No RTOS Wrapper OSAL**: Never wrap tasks, queues, mutexes, semaphores, timers, or events (`no osal_mutex_t / osal_sem_t`). Portable Zone A stays lock-free or uses synchronous `*_ops_t` / optional `lock_fn` callbacks; Zone B calls native RTOS APIs directly.
3. **No Built-In Bootloader/OTA Protocol**: `keel` supports multi-target builds (`boot` + `app`) and shared memory-map headers only. Image headers, full-image CRC/signing, and boot handoff protocols belong to the product or MCUboot—never `core/` or `bsp/keel_*.h`.
4. **No Hijacking `main(void)` or Polluting MCU Code for Host Tests**: `targets/<name>/main.c` owns `int main(void)`. Host presets build libraries and `tests/` executables only—never inject POSIX exit hooks into production tasks, build virtual silicon simulators, or leak ISA-specific rules (e.g., ARM Thumb bits) into `core/`.
5. **No Custom Python Binary/Disassembly/CMake Parsers or Fake Mocks**: Enforce section layout via `.ld` `ASSERT`, stack frames via `-Werror=stack-usage=`, and zero-heap via `-Wl,--wrap`. Never parse `objdump`/`readelf`/`.cmake` with regexes or embed fake C headers inside `tools/check.py`.
6. **No Uncompiled `#if` Branches or Codegen Backdoors**: Every `#if` hardware/compiler path must be compiled by a real preset in CI. Code for hardware without a preset (e.g., ARMv7-M CFSR, D-Cache/MPU) is deleted, and returns only together with a real board preset. Never dump vendor GUI `generated/` trees into `bsp/`.

## 3. Governance & Change Admission (阻断审计棘轮)

- **Immutable Charter**: AI agents must **never** modify `AGENTS.md` or `bsp/README.md` unless explicitly instructed by the user, and must never enshrine module-level struct/macro details as constitutional invariants.
- **Reproducible Defects & Tightened Contracts Only**: Modify infrastructure only to fix a reproducible compile/link error, UB, race/deadlock, arithmetic/buffer bug, or hardware fault. When a theoretical edge case arises (e.g., calling blocking RTOS APIs pre-scheduler), **tighten the contract or assert** instead of writing multi-mode compatibility glue. Concluding *"No blocking defects; keep current code as-is"* is preferred.
- **Disposable `demo_*` References**: `demo_*` targets/boards exist solely to exercise CI cross-builds upstream; downstream products must be able to delete all `demo_*` paths (`git rm -r`) with zero infrastructure edits.

## 4. Authoritative References & Verification

- Architecture, concurrency & memory layout: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)
- BSP, MCU, RTOS & `.ld.S` porting rules: [bsp/README.md](bsp/README.md)
- ISO C17 & BARR-C:2018 coding rules: [docs/CODING_STYLE.md](docs/CODING_STYLE.md)
- **Mandatory pre-completion gate**: `python3 tools/check.py ci` (fast inner loop: `python3 tools/check.py arch` or `python3 tools/check.py lint --preset <name>`).
