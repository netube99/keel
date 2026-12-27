# AGENTS.md — Engineering Constitution & Context Map

`keel` is an **MCU Firmware Skeleton & Build System** for 32-bit ISO C17 projects: **Restrained · Practical · Disciplined (克制、务实、规范)** — core readable end-to-end in 30 minutes, preferring compiler/linker/CMake physics over runtime glue.

## 1. Dual Top Anchors (Co-Equal; Neither Overrides the Other)

Every change must satisfy **both** anchors simultaneously; never trade one off against the other or satisfy a rule mechanically at the expense of real engineering quality:

- **A. Physical & Engineering Realism**: Respect real MCU envelopes (SRAM/Flash, stack, timing, fault safety) and right-way causality (`real constraints → minimal infra → targets`). Prefer **subtraction and root-cause simplification** over workarounds; legacy branches yield to engineering reality.
- **B. Hard Architectural Invariants (Upstream & Downstream)**:
  1. **No Global `hal/` & Strict `#include` DAG**: Passive `drivers/` use injected `*_ops_t`; `bsp/` talks directly to vendor SDKs; `third_party/` is read-only.
  2. **No RTOS Wrapper OSAL**: Never wrap tasks/queues/mutexes/semaphores (`no osal_mutex_t`); Zone A stays OS-free, Zone B calls native RTOS APIs.
  3. **No Built-In Bootloader/OTA Protocol**: Multi-target memory maps and `.ram_fault` only; image format, signing, and handoff belong to the product or MCUboot.
  4. **Target-Owned `main(void)` & Non-Invasive Host Tests**: `targets/<t>/main.c` owns `int main(void)`; no POSIX exit hooks or ISA leaks in `core/`.
  5. **Compiler/Linker Physics Over Brittle Scripts or Fake SDK Mocks**: Enforce layout via `.ld` `ASSERT`, stack via `-Werror=stack-usage=`, zero-heap via `-Wl,--wrap`. Never parse `objdump`/`readelf`/`nm`/`.cmake` in automated build/gate scripts, and never mock vendor SDKs/registers (use lightweight in-memory `*_ops_t` stubs for driver unit tests).
  6. **No Dead Platform Code or Vendor GUI `generated/` Dumps**: Every `#if` or CMake branch containing executable C/ASM logic, data definitions, or chip/port enumerations must compile in a realistic active build or host test — prune unused ones rather than fabricating coverage. Existing documented zero-logic declarative seams (defaults, optional config probes, linker include slots) need no artificial callers; never add speculative hooks.

**Conflict & Boundary Escalation**: When **1A** and **1B** collide, a budget ceiling blocks clean code, or a root-cause fix requires editing `AGENTS.md` or upstream Tier 0/1 infrastructure, **stop instead of shipping a workaround** — surface the trade-off, propose the root-cause/subtraction fix, and wait for maintainer approval.

## 2. Ownership & Scope-Specific Governance (Subordinate to §1)

### Downstream Product Repos (Copy-and-Own from Release Tag)
*After forking into a product repo, remove the Upstream subsection below and record your product's MCU targets, safety envelope, and hardware/protocol docs here.*
1. **Tier 0 (Keep Stable)**: §1B invariants, `core/`, `core/port.h`, `core/assert.h`, `bsp/keel_bsp.h` (backward-compatible payload conventions such as `aux[]` semantics are fine).
2. **Tier 1 (Modify/Extend In Place)**: `bsp/mcu/common/`, `bsp/rtos/`, `cmake/` (custom toolchains in `cmake/toolchains/`), `CMakeLists.txt` (additional runtimes/diag), `tools/check.py` (RTOS allowlists), and product `AGENTS.md`. Keep Tier 1 free of board pinouts, product logic, and closed chip enumerations where `mcu.cmake`/config delegation suffices (see [bsp/README.md](bsp/README.md)).
3. **Tier 2 (Uncapped Product Zone)**: `bsp/bsp_*.h`, `bsp/mcu/<chip>/`, `bsp/boards/`, `drivers/`, `middleware/`, `targets/`, `tests/product/` (`check.py arch` enforces DAG/isolation without hard SLOC caps).

### Upstream `keel` Skeleton Only (Remove After Downstream Fork)
- **Asymmetric Change Policy**: Be **skeptical of additions** (new APIs, abstractions, glue, or hooks require a reproducible defect or concrete active-preset need; never unilaterally raise `arch --upstream` SLOC/file ceilings) and **welcoming of root-cause decoupling & net subtraction** (defects, tightened contracts/asserts, pruning dead platform branches, delegating closed enumerations). Treat Soft Warn as a consolidation trigger; never game budgets via obfuscation, stripping comments/tests, or offloading into `demo_*` (escalate via §1 if clarity or approved gates require a budget decision).
- **Document & Infra Authority**: Never silently edit `AGENTS.md` or modify Tier 0/1 infra during routine board/demo work without approval (update contract docs only when their contract changes or requested) — **actively propose edits** when a rule-reality mismatch surfaces.
- **Disposable `demo_*`**: Downstream products must be able to `git rm -r` all `demo_*` paths with zero infrastructure edits.
- **Defect-Gated Review Discipline**: Reviews of Tier 0/1 infrastructure must report only verifiable compile/link failures, runtime/safety defects, or §1B invariant violations. Suppress speculative ergonomics, premature generalization, and synthetic checklists; explicit minimal boilerplate is an intentional trade-off for readability, not a defect. If no concrete defect exists, report zero findings and keep the baseline frozen.
- **Constitution Hygiene**: Enforce deterministic rules via compilers, linkers, or `tools/check.py` first, layer docs second, and root prose last; never append single-incident patches — keep `AGENTS.md` concise (one-in-one-out).

## 3. Progressive Disclosure Map (Read Before Editing)

| When touching or working on | Must read first |
| :--- | :--- |
| `core/*`, versioning, `.fw_info`, board revisions | [core/README.md](core/README.md) |
| `bsp/*`, `*.ld.S`, RTOS porting, crash blackbox, Tier 1 ISA/MCU extension | [bsp/README.md](bsp/README.md) |
| `drivers/*` or shared `*_ops_t` contracts | [drivers/README.md](drivers/README.md) |
| `middleware/*` (Zone A or `middleware/rtos/`) | [middleware/README.md](middleware/README.md) |
| `targets/*`, `CMake*`, cross-layer architecture | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| Any `.c` / `.h` edit or code review | [docs/CODING_STYLE.md](docs/CODING_STYLE.md) |

## 4. Commands & Verification Gate

```bash
python3 tools/check.py arch                    # ~100 ms #include DAG & isolation (+ --upstream in keel)
python3 tools/check.py format [--check]        # BARR-C:2018 clang-format (staged: --staged)
cmake --preset <p> && cmake --build --preset <p>
ctest --test-dir build/<host_preset> --output-on-failure
python3 tools/check.py lint --preset <p>       # Cross-toolchain clang-tidy for one preset
python3 tools/check.py stack [--preset <p>]    # Per-function GCC .su stack usage
python3 tools/check.py ci [--strict]           # Full -Werror build matrix, ctest & lint
```

- Passing `check.py ci` (plus `arch --upstream` upstream) is a mandatory floor, not proof of sound design; report any `SKIP`ped presets explicitly (`ci --strict` for full-matrix claims) and distinguish compile/host-test checks from on-target hardware verification.
- **Commit format (Conventional Commits 1.0.0)**: Use `<type>(<scope>): <concise summary>` (`feat`, `fix`, `refactor`, `perf`, `test`, `build`, `ci`, `docs`, `chore`; optional `!` for breaking changes; scopes follow layers/subsystems such as `core`, `bsp`, `rtos`, `drivers`, `build`, `tools`, `tests`, `docs`, `arch`; no trailing period). For non-trivial changes, leave a blank line, list concise per-module bullets explaining **what & why**, and finish with a `Verification:` / `验证：` section recording actual gates run, any `SKIP`s, and host/QEMU vs on-target hardware coverage.
