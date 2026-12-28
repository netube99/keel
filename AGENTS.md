# AGENTS.md — Engineering Constitution & Context Map

`keel` is a **copy-and-own MCU firmware starting point** for 32-bit ISO C17 projects: a minimal runnable skeleton, a deterministic build/verification contract, and a minimal hardware/fault safety contract. It is **not** a runtime framework, SDK, HAL/OSAL, bootloader/OTA stack, or driver library. Upstream commits to the self-consistency of each release tag, not cross-version API compatibility or downstream merges.

## 1. Invariants (Restrained · Practical · Disciplined)

1. **No global `hal/` or device registry**: `drivers/` are passive with injected `*_ops_t`; `bsp/` talks directly to vendor SDKs; `third_party/` is read-only.
2. **No RTOS wrapper OSAL**: Zone A (`core/`, `drivers/`, portable `middleware/`) is OS/ISA/SDK-free; Zone B calls native RTOS APIs directly.
3. **No built-in bootloader/OTA protocol**: only memory-map slots, `.fw_info`, and `.ram_fault`; image format, signing, and handoff belong to the product.
4. **Target-owned `main(void)` and testable core**: `targets/<t>/main.c` owns `int main(void)`; `core/` has no ISA/POSIX/RTOS/vendor assumptions; host tests use lightweight `*_ops_t` stubs, never vendor SDK/register mocks.
5. **Compiler/linker/test physics first**: enforce layout with `.ld ASSERT`, stack with `-Werror=stack-usage`, zero heap with `-Wl,--wrap`, and behavior with host/ctest/QEMU. Do not replace them with brittle `objdump`/`readelf`/`nm`/`.cmake` parsing scripts.
6. **No dead platform branches or speculative hooks**: every `#if`/CMake branch with executable logic or data must compile in an active preset or host test; prune unused ones. Never add a speculative hook/API or unbuilt architecture branch; downstream edits its copy in place. Documented target/board config variables and zero-logic config probes are the only declarative seams.
7. **Static allocation and bounded stack**: no dynamic heap, no recursion, no 64-bit software division on hot paths.

## 2. Ownership, Changes & Stopping Rules

- **Upstream boundary**: upstream hosts only skeleton/build/verification assets and the disposable QEMU `demo_*` reference/CI fixtures. Non-demo product code belongs downstream; `tools/check.py arch --upstream` enforces this purity and reports no SLOC/file budgets.
- **Downstream copy-and-own**: start from a release tag, copy the repository, and own all files. Modify any layer in place; downstream does not rebase on upstream and upstream does not track downstream. Tier guidance: Tier 0 contracts = `core/`, `core/port.h`, `core/assert.h`, `bsp/keel_bsp.h`; Tier 1 = `bsp/mcu/common/`, `bsp/rtos/`, `cmake/`, `CMakeLists.txt`, `tools/check.py`; Tier 2 = `bsp/bsp_*.h`, `bsp/mcu/<chip>/`, `bsp/boards/`, `drivers/`, `middleware/`, `targets/`, `tests/product/`.
- **Evidence gate**: a change is allowed only with A) a reproducible failure in an active preset or real product, B) an ISO C17/ARM/CMSIS standard/ABI safety defect with official spec + minimal PoC and no speculative branches, or C) a reproducible docs/build/gate inconsistency. No evidence: output zero findings and keep current code. Fix only A/B/C; no "while here" changes.
- **One owner, rules are liabilities**: the maintainer makes the final accept/reject call; subagents provide evidence, not requirements. Prefer deleting code/rules to adding them. A new gate/rule/config/API must replace or delete an existing one (`one-in-one-out`) with a negative test; if a rule blocks cleaner code, fix or delete the rule. Never distort readability or delete tests to satisfy a budget. Stop when the reproduction passes and `check.py ci --strict` (+ `arch --upstream`) is green.
- **Records**: append rejected/frozen decisions and reopen conditions to [docs/DECISIONS.md](docs/DECISIONS.md); do not add `REDTEAM.md`/rule-ID/canary process files or batch-rewrite docs without a concrete inconsistency.

## 3. Demo, Verification & Progressive Disclosure

- `demo_*` assets (`bsp/boards/demo_*`, `bsp/mcu/demo_*`, `drivers/demo_*`, `targets/demo_*`, `tests/demo_*`, `bsp/bsp_demo_*`) are disposable examples/CI fixtures: deleting all `demo_*` paths and demo presets must leave the skeleton buildable/testable; non-demo code never includes `demo_*` headers; demo-only needs never justify a new infrastructure hook or switch.
- Upstream validates only the active QEMU Cortex-M4F baseline. Other ISAs/cores/features are downstream porting guidance, not unbuilt upstream code.
- Read the matching document before editing: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), [core/README.md](core/README.md), [bsp/README.md](bsp/README.md), [drivers/README.md](drivers/README.md), [middleware/README.md](middleware/README.md), [docs/CODING_STYLE.md](docs/CODING_STYLE.md), [docs/DECISIONS.md](docs/DECISIONS.md).

## 4. Commands & Verification Gate

```bash
python3 tools/check.py arch [--upstream]   # ~100 ms include DAG/isolation (+ upstream purity)
python3 tools/check.py format [--check]    # BARR-C:2018 clang-format (staged: --staged)
python3 tools/check.py lint [--preset <p>] # Cross-toolchain clang-tidy
python3 tools/check.py stack [--preset <p>] --fail-dynamic
python3 tools/check.py ci --strict         # -Werror builds, host ctest, lint, firmware stack check
```

- Passing `ci --strict` (plus `arch --upstream` upstream and QEMU boot→app smoke in CI) is the mandatory floor; report skipped presets and distinguish host/QEMU from on-target hardware.
- Commit format: Conventional Commits 1.0.0 (`<type>(<scope>): <summary>`), with per-module what/why bullets for non-trivial changes and a `验证：` section naming gates, skips, and host/QEMU vs hardware coverage.
