# keel

A minimal, disciplined **software engineering and build-verification skeleton** for 32-bit embedded C17 projects — supporting single-firmware and multi-firmware (`boot` + `app*`) repositories without vendor IDE lock-in or framework bloat.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), [docs/CODING_STYLE.md](docs/CODING_STYLE.md), [AGENTS.md](AGENTS.md), and [bsp/AGENTS.md](bsp/AGENTS.md) for governing rules.

## Layout & Ownership Boundaries

- `keel_*` / `KEEL_*` symbols & `bsp/keel_*.h` — **keel core infrastructure** (runtime, OSAL, logging, ABI, hardware/boot porting contracts).
- `demo_*` targets, drivers, middleware, boards, MCUs, and presets — **permanent official reference & CI verification**, isolated via the multi-target build system so product targets never compile or depend on `demo_*`.
- Product code — lives in non-`demo_*` `targets/<name>/`, `drivers/`, `middleware/`, `bsp/bsp_<domain>.h`, `bsp/boards/<board>/`, and `bsp/mcu/<mcu>/`.

Directory map:

- `core/` — OS- & hardware-agnostic `keel_*` runtime, ABI, reset causes, and OSAL primitives
- `drivers/` — passive, chip-independent device drivers (`*_ops_t` callbacks; includes `demo_led.*` reference)
- `middleware/` — reusable stateful modules (portable by default; RTOS-only under `middleware/rtos/`; includes `demo_kv.*` reference)
- `targets/<name>/` — isolated firmware units (`target.cmake` declares OSAL, drivers, middleware, board modules, stack/log policy)
- `bsp/` — sole hardware/RTOS boundary (`bsp/keel_*.h` base contracts, product `bsp/bsp_*.h`, `bsp/demo_*.h`, `bsp/mcu/`, `bsp/boards/`, `bsp/rtos/`)
- `third_party/` — strictly read-only external submodules
- `tests/` & `tools/check.py` — host test suites (`tests/test_keel_core.c` + per-target `tests.cmake`) and automated quality gates

## Prerequisites

- `cmake` (>= 3.21), `ninja`, `python3`
- Host C17/C++17 toolchain (`gcc`/`clang`), `clang-format`, `clang-tidy`
- Target cross-compiler and flasher for hardware presets

## Quick Start

```bash
# Clone (optional submodules marked update=none in .gitmodules are skipped by default)
git clone --recursive <repo-url>

# Fetch an opt-in submodule manually when building a preset that requires it
git submodule update --init --checkout <submodule-path>

# Configure & build any preset from CMakePresets.json
cmake --preset host_sim_demo && cmake --build --preset host_sim_demo
ctest --test-dir build/host_sim_demo --output-on-failure

# Flash an embedded preset (non-standalone slots default to sector erase)
cmake --build --preset demo_at_start_l021_app --target flash
```

## Automated Quality Gates

```bash
python3 tools/check.py format                 # Auto-format project C/H files (BARR-C:2018)
python3 tools/check.py arch                   # Fast layered/cross-board/demo_* #include DAG check
python3 tools/check.py lint --preset <name>   # Single-preset clang-tidy
python3 tools/check.py all                    # Format check + arch + parallel clang-tidy
python3 tools/check.py ci                     # Full -DENABLE_WERROR=ON build, host sim & ctest matrix
python3 tools/check.py stack [--preset <p>]   # Per-function stack report from GCC .su files
python3 tools/check.py install-hooks          # Install git pre-commit hook (staged format + arch)
```

## Starting a Real Product from `keel`

You do **not** need to delete `demo_*` files — they stay isolated behind `KEEL_TARGET=demo_*` presets as living adaptation references and CI checks for `keel` infrastructure:

1. **Create your product target**: Add `targets/<app>/target.cmake` (non-`demo_` names are auto-selected by default when omitted; `demo_*` targets are only compiled when explicitly requested).
2. **Single-firmware product**: Use `KEEL_TARGET_DEFAULT_SLOT "standalone"` (the default) — `RAM_HANDOFF` is `0 B`, multi-firmware BSP code is omitted, and weak `keel_boot_*` stubs link automatically with zero backup-register side effects.
3. **Add product MCU / board**: Follow [bsp/AGENTS.md](bsp/AGENTS.md), implement `keel_osal_port_*` and `keel_bsp_*` (plus `keel_boot_token_*` and `keel_board_add_cortex_m_boot()` if multi-firmware), and add product presets in `CMakePresets.json`.
4. **Add product drivers / middleware**: Place sources in `drivers/` and `middleware/`, list them in `KEEL_TARGET_DRIVERS` / `KEEL_TARGET_MIDDLEWARE` (or optional `drivers/sources.cmake` / `middleware/sources.cmake`), and declare product board contracts in `bsp/bsp_<domain>.h` — no root `CMakeLists.txt` edits required.
