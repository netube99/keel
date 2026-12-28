# Decisions & Frozen Scope

Append-only record of rejected/frozen proposals and reopen conditions. One entry per decision; no design essays.

## Frozen / Rejected

- Built-in bootloader/OTA protocol, image format, signing, and slot state machine: product/MCU-specific; reopen only with a concrete product requirement for shared upstream code.
- Vendor SDK board demo matrix / multi-architecture upstream demos: upstream CI keeps only the QEMU M4F baseline; reopen only with real hardware and a maintained CI fixture.
- Uncompiled architecture branches, weak hooks, or configuration switches for future cores: upstream compiles only active presets; reopen only with an active preset + CI or a spec/ABI PoC that needs no new branch.
- SLOC/file-count hard budgets or soft warnings as gates: never as a gate; size is an observation, not a quality target.
- ELF/`objdump`/`readelf`/`nm` parsing gates and embedded mock CMSIS C in tools: reopen only if compiler/linker/test physics cannot express the check.
- Review-driven bulk hardening and theoretical P2 sweeps: reopen only with A/B/C evidence per AGENTS.md; otherwise record and close.
- Generic drivers, middleware, filesystems, network stacks, printf replacements, and allocator/container libraries in upstream: reopen only when a minimal pattern is proven by two real products and fits the skeleton.
- Global HAL, device registry, OSAL wrappers, task/queue/mutex abstractions: frozen by the project identity in AGENTS.md.
- Upstream sync/rebase compatibility machinery for downstream products: incompatible with copy-and-own release tags.
- `docs/REDTEAM.md`, rule-ID registries, canary farms, and additional meta-governance documents: rejected; use AGENTS.md + this file.

## 2026-12-28 Convergence Reset

- Confirmed identity: copy-and-own starting point + deterministic build/verification contract + minimal hardware/fault safety contract; upstream promises tag self-consistency, not cross-version API compatibility.
- Removed SLOC/file-budget gates; `tools/check.py` limited to format, include DAG/isolation, lint, stack, CI, hooks.
- Rolled back global external-header relaxation in portable `middleware/`; third-party integration is target/board-owned or a downstream copy edit. Upstream validates only the QEMU Cortex-M4F baseline.
- Froze demo scope to minimal QEMU `demo_boot`/`demo_app`(+`demo_app_rtt`); deleting all `demo_*` paths and presets must keep the skeleton buildable/testable.
- Pruned unused hooks/config: `keel_target_configure()`, `keel_board_add_flash_target()`, `NO_SYSTICK`, `KEEL_HOST_FREERTOS_CFG_DIR`, `KEEL_STACK_USAGE_LIMIT`, linker extra-section/PHDR/custom-ramfunc slots, and the unexercised `middleware/rtos` CMake/check branch; downstream edits its copy instead.
- Reopen rules: a frozen item requires a new A/B/C evidence record, an explicit reopen condition, and maintainer approval; never reintroduce it by a review sweep or a passing "while here" patch.
