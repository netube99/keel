# keel

An **MCU Firmware Skeleton & Build System** for 32-bit embedded C17 projects — relying on CMake, compiler, and linker physics rather than vendor IDE lock-in or runtime framework bloat.

Governing rules: [AGENTS.md](AGENTS.md) · [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) · [bsp/README.md](bsp/README.md) · [docs/DECISIONS.md](docs/DECISIONS.md)

## Directory Layout

- `core/` — OS- & ISA-agnostic C17 primitives (`types`, `err`, `assert`, lock-free SPSC `ringbuf`, 32-bit `log` with panic passthrough, `crc`, `fw_info`)
- `drivers/` — passive, chip-independent device drivers (`*_ops_t` dependency inversion)
- `middleware/` — reusable stateful modules (Zone A, OS- and hardware-agnostic; downstream extends its copy for RTOS-native modules)
- `targets/<name>/` — isolated firmware executables owning `int main(void)` and `target.cmake`
- `bsp/` — sole hardware & RTOS boundary (`bsp/keel_bsp.h`, product `bsp/bsp_*.h`, `bsp/mcu/`, `bsp/boards/`, `bsp/rtos/`)
- `cmake/` — target-scoped warnings, toolchain files, firmware post-build & `.ld.S` preprocessing helpers
- `third_party/` — strictly read-only external submodules (`SYSTEM`, `-w`)
- `tests/` & `tools/check.py` — host unit/sanitizer test suites (`ctest`) and fast architectural/lint/stack gates

## Prerequisites

- `cmake` (>= 3.21), `ninja`, `python3`
- Host C17/C++17 compiler (`gcc`/`clang`), `clang-format`, `clang-tidy`
- Cross-compiler (`arm-none-eabi-gcc`) and `qemu-system-arm` (or hardware flasher such as `pyocd`) for embedded presets

## Quick Start

```bash
# Clone with submodules
git clone --recursive https://github.com/netube99/keel.git

# Run host unit & sanitizer tests
cmake --preset <host_preset> && cmake --build --preset <host_preset>
ctest --test-dir build/<host_preset> --output-on-failure

# Build an embedded target preset (e.g. demo_boot / demo_app)
cmake --preset demo_boot && cmake --build --preset demo_boot
cmake --preset demo_app  && cmake --build --preset demo_app

# Run the combined boot -> app demo in QEMU (MPS2-AN386 Cortex-M4F)
qemu-system-arm -M mps2-an386 -nographic -monitor none -serial stdio \
  -kernel build/demo_boot/firmware.elf -device loader,file=build/demo_app/firmware.elf
```

## Automated Quality Gates

```bash
python3 tools/check.py format                 # Format project C/H/C++ files (BARR-C:2018)
python3 tools/check.py arch                   # ~100 ms #include DAG & isolation check (--upstream adds purity)
python3 tools/check.py lint --preset <name>   # Cross-toolchain clang-tidy for one preset
python3 tools/check.py all                    # Format check + arch + parallel clang-tidy
python3 tools/check.py ci [--strict]          # Full -Werror build/ctest/lint + firmware stack --fail-dynamic (--strict fails on skipped presets)
python3 tools/check.py stack [--preset <p>]   # Per-function stack usage report from .su files (CI runs --fail-dynamic on firmware presets)
python3 tools/check.py install-hooks          # Install git pre-commit hook (format + arch)
```

## Starting a Real Product from `keel`

> **Recommended baseline**: Start downstream product repositories from a **versioned release tag** using `git clone --recursive --branch v0.1.1 --depth 1 https://github.com/netube99/keel.git` (the GitHub release tarball does **not** include git submodules; if you extract a tarball you must populate `third_party/` separately), then re-initialize your product repo after the recursive clone so submodule contents are present. Every product can then trace back to an exact `keel` release version. Note that `keel`'s own version (`CMakeLists.txt`) is independent of your firmware versions — each target owns its own `KEEL_TARGET_VERSION` in `targets/<app>/target.cmake`.

1. **Add your board & MCU port**: Create `bsp/mcu/<mcu>/` and `bsp/boards/<board>/` (`board_memmap.h` + `board.ld.S`) following [bsp/README.md](bsp/README.md).
2. **Adapt platform infrastructure in place**: Once you copy a release tag, you own every file and may modify any layer in place; the Tier 0/1/2 notes in [AGENTS.md](AGENTS.md) are ownership guidance, not an upstream compatibility contract. `tools/check.py arch` enforces the include DAG/isolation in your copy; `--upstream` is only for upstream `keel` CI purity.
3. **Create your firmware target(s)**: Add `targets/<app>/main.c` (owning `int main(void)`) and `targets/<app>/target.cmake` (declaring `KEEL_TARGET_VERSION`, `baremetal` or `freertos`, and required `drivers/` / `middleware/`), then add presets in `CMakePresets.json`. For multi-firmware products, add `targets/boot/` sharing the board's `board_memmap.h` slots.
4. **Remove upstream `demo_*` exemplars (optional)**: All `demo_*` / `bsp_demo_*` paths (`bsp/bsp_demo_*`, `bsp/boards/demo_*`, `bsp/mcu/demo_*`, `drivers/demo_*`, `targets/demo_*`, `tests/demo_*`) are isolated upstream CI references — delete them cleanly (`git rm -r`) and remove the `demo_boot` / `demo_app` / `demo_app_rtt` entries from `CMakePresets.json` whenever your own product presets are in place; the remaining skeleton must still build and pass host tests.
5. **Add product host unit tests (optional)**: Place product tests under `tests/product/` with a `CMakeLists.txt` using `keel_add_host_test(<name> [FREERTOS] SRCS ... DRIVERS ... MIDDLEWARE ... LIBS ... DEFS ...)`; `tests/CMakeLists.txt` includes it automatically.
