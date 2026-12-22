# keel

An **MCU Firmware Skeleton & Build System** for 32-bit embedded C17 projects — relying on CMake, compiler, and linker physics rather than vendor IDE lock-in or runtime framework bloat.

Governing rules: [AGENTS.md](AGENTS.md) · [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) · [bsp/README.md](bsp/README.md) · [docs/CODING_STYLE.md](docs/CODING_STYLE.md)

## Directory Layout

- `core/` — OS- & ISA-agnostic C17 primitives (`types`, `err`, `assert`, lock-free SPSC `ringbuf`, 32-bit `log` with panic passthrough, `crc`, `fw_info`)
- `drivers/` — passive, chip-independent device drivers (`*_ops_t` dependency inversion)
- `middleware/` — reusable stateful modules (OS-free in `middleware/`; native-RTOS in `middleware/rtos/`)
- `targets/<name>/` — isolated firmware executables owning `int main(void)` and `target.cmake`
- `bsp/` — sole hardware & RTOS boundary (`bsp/keel_bsp.h`, product `bsp/bsp_*.h`, `bsp/mcu/`, `bsp/boards/`, `bsp/rtos/`)
- `cmake/` — target-scoped warnings, toolchain files, firmware post-build & `.ld.S` preprocessing helpers
- `third_party/` — strictly read-only external submodules (`SYSTEM`, `-w`)
- `tests/` & `tools/check.py` — host unit/sanitizer test suites (`ctest`) and fast architectural/lint/budget gates

## Prerequisites

- `cmake` (>= 3.21), `ninja`, `python3`
- Host C17/C++17 compiler (`gcc`/`clang`), `clang-format`, `clang-tidy`
- Cross-compiler (`arm-none-eabi-gcc`) and flasher (`pyocd`) for hardware presets

## Quick Start

```bash
# Clone (optional vendor MCU SDKs marked update=none in .gitmodules are skipped by default)
git clone --recursive https://github.com/netube99/keel.git

# Optional: fetch reference MCU SDK(s) only when building demo hardware presets
git submodule update --init --checkout third_party/at32l021_sdk third_party/at32f435_437_sdk

# Run host unit & sanitizer tests
cmake --preset <host_preset> && cmake --build --preset <host_preset>
ctest --test-dir build/<host_preset> --output-on-failure

# Build & flash an embedded target preset
cmake --preset <board_preset> && cmake --build --preset <board_preset>
cmake --build --preset <board_preset> --target flash
```

## Automated Quality Gates

```bash
python3 tools/check.py format                 # Format project C/H/C++ files (BARR-C:2018)
python3 tools/check.py arch                   # ~100 ms #include DAG & LOC budget check
python3 tools/check.py lint --preset <name>   # Cross-toolchain clang-tidy for one preset
python3 tools/check.py all                    # Format check + arch + parallel clang-tidy
python3 tools/check.py ci                     # Full -Werror preset build & ctest matrix
python3 tools/check.py stack [--preset <p>]   # Per-function stack usage report from .su files
python3 tools/check.py install-hooks          # Install git pre-commit hook (format + arch)
```

## Starting a Real Product from `keel`

> **Recommended baseline**: Start downstream product repositories from a **versioned release tag** (e.g. a release tarball from `https://github.com/netube99/keel/releases` or `git clone --branch v0.1.0 --depth 1 https://github.com/netube99/keel.git`, then re-initialize your product repo) rather than tracking `main` loosely, so every product can trace back to an exact `keel` release version. Note that `keel`'s own version (`CMakeLists.txt`) is independent of your firmware versions — each target owns its own `KEEL_TARGET_VERSION` in `targets/<app>/target.cmake`.

1. **Add your board & MCU port**: Create `bsp/mcu/<mcu>/` and `bsp/boards/<board>/` (`board_memmap.h` + `board.ld.S`) following [bsp/README.md](bsp/README.md).
2. **Adapt platform infrastructure in place (when needed)**: Once bootstrapped into a product repo, you own the skeleton. Keep `core/`, top-level contracts (`core/port.h`, `core/assert.h`, `bsp/keel_bsp.h`), and the `#include` DAG intact, while freely modifying or extending `bsp/mcu/common/` (e.g., newer Cortex-M cores or sibling `<arch>_*` kits for RISC-V), `bsp/rtos/`, `cmake/toolchains/`, and `AGENTS.md` to fit your hardware and RTOS (`tools/check.py arch` enforces DAG/isolation without hard SLOC caps downstream; `--upstream` is for upstream `keel` CI).
3. **Create your firmware target(s)**: Add `targets/<app>/main.c` (owning `int main(void)`) and `targets/<app>/target.cmake` (declaring `KEEL_TARGET_VERSION`, `baremetal` or `freertos`, and required `drivers/` / `middleware/`), then add presets in `CMakePresets.json`. For multi-firmware products, add `targets/boot/` sharing the board's `board_memmap.h` slots.
4. **Remove upstream `demo_*` exemplars (optional)**: All `demo_*` targets, boards, MCUs, and presets are isolated upstream CI references — delete them cleanly (`git rm -r`) whenever your own product presets are in place.
5. **Add product host unit tests (optional)**: Place product tests under `tests/product/` with a `CMakeLists.txt` using `keel_add_host_test(<name> [FREERTOS] SRCS ... DRIVERS ... MIDDLEWARE ... LIBS ...)`; `tests/CMakeLists.txt` includes it automatically.
