# AGENTS.md — Engineering Constitution & Context Map

## 1. Charter & Convergence Philosophy

`keel` is strictly an **MCU Firmware Skeleton & Build System** for 32-bit ISO C17 projects: unidirectional `#include` DAG, passive `drivers/`, Two-Zone OS boundary, target-owned `int main(void)`, C-preprocessed `.ld.S`, link-time zero-heap, `.ram_fault` persistence, and fast machine gates.

- **Restrained · Practical · Disciplined (克制、务实、规范)**: Keep core readable end-to-end in 30 minutes; prefer compiler/linker/CMake physics over runtime glue.
- **One-In-One-Out & Machine Budgets**: SLOC and file-count limits are enforced solely by `python3 tools/check.py arch` (SSOT in `tools/check.py`; product-zone code is uncapped downstream). Never raise ceilings or strip comments/tests to game counts; treat Soft Warn as a consolidation trigger.

## 2. Explicit Anti-Goals (Global Red Lines)

1. **No Global `hal/` Layer**: Passive `drivers/` use injected `*_ops_t`; `bsp/` talks directly to vendor SDKs.
2. **No RTOS Wrapper OSAL**: Never wrap tasks/queues/mutexes/semaphores (`no osal_mutex_t`); Zone A stays OS-free, Zone B calls native RTOS APIs.
3. **No Built-In Bootloader/OTA Protocol**: Multi-target memory maps only; image headers, signing, and handoff belong to the product or MCUboot.
4. **No Hijacking `main(void)` or Polluting MCU Code for Host Tests**: `targets/<t>/main.c` owns `int main(void)`; no POSIX exit hooks or ISA leaks in `core/`.
5. **No Custom Binary/CMake Regex Parsers or Fake Mocks**: Enforce layout via `.ld` `ASSERT`, stack via `-Werror=stack-usage=`, zero-heap via `-Wl,--wrap` (never parse `objdump`/`readelf`/`.cmake`).
6. **No Uncompiled `#if` Branches or Vendor GUI `generated/` Dumps**: Every `#if` hardware/compiler path must compile in an active CI preset.

## 3. Governance & Change Admission

- **Document Protection**: `AGENTS.md` is **Immutable** (never edit unless explicitly instructed by the user). `docs/ARCHITECTURE.md`, `docs/CODING_STYLE.md`, `core/README.md`, and `bsp/README.md` are **Protected** (update only when explicitly requested or when changing their underlying contract).
- **Reproducible Defects & Tightened Contracts Only**: Modify infrastructure only for reproducible compile/link errors, UB, races, arithmetic/buffer bugs, or hardware faults; tighten contracts/asserts over adding compatibility glue. Concluding *"No blocking defects; keep as-is"* is preferred.
- **Disposable `demo_*` Exemplars**: Downstream products must be able to `git rm -r` all `demo_*` paths with zero infrastructure edits.

## 4. Progressive Disclosure Map (Read Before Editing)

| When touching or working on | Must read first |
| :--- | :--- |
| `core/*`, versioning, `.fw_info`, board revisions | [core/README.md](core/README.md) |
| `bsp/*`, `*.ld.S`, RTOS porting, crash blackbox | [bsp/README.md](bsp/README.md) |
| `drivers/*` or shared `*_ops_t` contracts | [drivers/README.md](drivers/README.md) |
| `middleware/*` (Zone A or `middleware/rtos/`) | [middleware/README.md](middleware/README.md) |
| `targets/*`, `CMake*`, cross-layer architecture | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| Any `.c` / `.h` edit or code review | [docs/CODING_STYLE.md](docs/CODING_STYLE.md) |

## 5. Mandatory Verification Gate

- **Pre-completion gate**: `python3 tools/check.py ci` (fast inner loop: `python3 tools/check.py arch` / `python3 tools/check.py lint --preset <name>`).
