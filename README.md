# keel

A minimal, disciplined **software engineering and build-verification skeleton** for 32-bit embedded C17 projects — supporting single-firmware and multi-firmware (`boot` + `app*`) repositories without vendor IDE lock-in or framework bloat.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), [docs/CODING_STYLE.md](docs/CODING_STYLE.md), [AGENTS.md](AGENTS.md), and [bsp/AGENTS.md](bsp/AGENTS.md) for governing rules.

## Layout

- `core/` — OS- & hardware-agnostic primitives (`types`, `err`, `assert`, `crc32`, `log`, `ringbuf`, `fw_info`, `boot_handoff`, `osal`)
- `drivers/` — passive, chip-independent device drivers (`*_ops_t` callbacks)
- `middleware/` — reusable stateful modules (portable by default; RTOS-only under `middleware/rtos/`)
- `targets/<name>/` — isolated firmware units (`target.cmake` declares OSAL, dependencies, board modules, stack/log policy)
- `bsp/` — sole hardware/RTOS boundary (`bsp/bsp*.h` contracts, `bsp/mcu/`, `bsp/boards/`, `bsp/rtos/`)
- `third_party/` — strictly read-only submodules (SDKs, RTOS, RTT)
- `tests/` & `tools/check.py` — host tests (baremetal, FreeRTOS POSIX, ASan/UBSan, boot lifecycle) and automated quality gates

## Prerequisites

- `cmake` (>= 3.21), `ninja`, `python3`
- Host C17/C++17 toolchain (`gcc`/`clang`), `clang-format`, `clang-tidy`
- Target cross-compiler (e.g., `arm-none-eabi-gcc`) & flasher (e.g., `pyocd`) for hardware presets

## Quick Start

```bash
# Clone (fetches FreeRTOS + SEGGER RTT; demo MCU SDK is opt-in via update=none)
git clone --recursive <repo-url>

# Optional: fetch the demo hardware SDK only if building demo_at_start_l021* presets
git submodule update --init --checkout third_party/at32l021_sdk

# Configure & build any preset from CMakePresets.json
cmake --preset host_sim && cmake --build --preset host_sim
ctest --test-dir build/host_sim --output-on-failure

# Flash an embedded preset (non-standalone slots default to sector erase)
cmake --build --preset <board_preset> --target flash
```

## Automated Quality Gates

```bash
python3 tools/check.py format                 # Auto-format project C/H files (BARR-C:2018)
python3 tools/check.py arch                   # Fast layered/cross-board #include DAG check
python3 tools/check.py lint --preset <name>   # Single-preset clang-tidy
python3 tools/check.py all                    # Format check + arch + parallel clang-tidy
python3 tools/check.py ci                     # Full -DENABLE_WERROR=ON build, host sim & ctest matrix
python3 tools/check.py stack [--preset <p>]   # Per-function stack report from GCC .su files
python3 tools/check.py install-hooks          # Install git pre-commit hook (staged format + arch)
```

## Adapting for a Product

1. **Detach reference demos**: Remove `demo_*` entries from `CMakePresets.json` (and opt-in SDK fetch from `.github/workflows/ci.yml`), rename `project(...)` in `CMakeLists.txt`, and replace sample logic under `targets/app/`.
2. **Single-firmware product**: Delete `targets/boot/` and multi-firmware presets; the sole remaining target auto-selects `KEEL_MEMORY_SLOT=standalone` (`RAM_HANDOFF = 0 B`, weak `bsp_boot_*` stubs via `bsp/bsp_boot_weak.c`).
3. **Baremetal-only product**: Optionally remove `bsp/rtos/`, `third_party/freertos_kernel`, `*_freertos` presets, and `KEEL_TARGET_SRCS_FREERTOS`.
4. **Add boards / MCUs / targets**: Follow [bsp/AGENTS.md](bsp/AGENTS.md) and declare slots/presets in `memory_map.cmake` and `CMakePresets.json`.
