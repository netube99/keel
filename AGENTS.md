# AGENTS.md — AI & Developer Collaboration Baseline

## 1. Core Invariants
1. **Architecture**: Follow [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Keep `third_party/` strictly read-only; keep `core/`, `drivers/`, and portable `middleware/` free of vendor SDK, RTOS, or board/MCU headers; keep reusable `drivers/` passive and self-contained via injected `*_ops_t` callbacks (no global `hal/` layer). In FreeRTOS projects, `app/` (and opt-in `middleware/rtos/`) may use native FreeRTOS APIs while remaining free of vendor SDK or board/MCU headers.
2. **Coding Standard**: Follow **BARR-C:2018** in [docs/CODING_STYLE.md](docs/CODING_STYLE.md).
3. **FreeRTOS App Discipline**: Static allocation only (`xTaskCreateStatic`, `xQueueCreateStatic`, `StaticTask_t`, `StaticQueue_t`; zero dynamic heap); serialize shared `LOG_*` output with `osal_mutex_t`; keep `app_run(max_cycles)` testable on `host_sim` / `host_sim_freertos` (use `#ifdef KEEL_FREERTOS_PORT_POSIX` for host stack sizing and `vTaskEndScheduler()`).

## 2. Reference Patterns (Read Existing Code First)
- **Driver (`*_ops_t` dependency inversion)**: [drivers/led.h](drivers/led.h) & [drivers/led.c](drivers/led.c)
- **Thread-safe static middleware**: [middleware/kv.h](middleware/kv.h) & [middleware/kv.c](middleware/kv.c)
- **Board CMake & `host_sim` stubs**: [bsp/boards/host_sim/board.cmake](bsp/boards/host_sim/board.cmake) & [bsp/boards/host_sim/board_init.c](bsp/boards/host_sim/board_init.c)
- **Host unit tests**: [tests/test_unit.c](tests/test_unit.c)

## 3. BSP / MCU Porting & Demo Cleanup
- **Before modifying or adding any real MCU/board under `bsp/`**, read [bsp/AGENTS.md](bsp/AGENTS.md).
- **Initial hardware bring-up**: Reference `bsp/boards/at_start_l021/` and `bsp/mcu/at32l021/` when porting your first real MCU/board.
- **Demo cleanup checklist** (once bring-up is done, or when starting a clean product repo):
  - Remove `bsp/boards/at_start_l021/`, `bsp/mcu/at32l021/`, `third_party/packs/`, and the `third_party/at32l021_sdk` submodule/entry in `.gitmodules`.
  - For baremetal-only projects, also remove `bsp/rtos/`, `third_party/freertos_kernel`, `app/app_freertos.c`, and `*_freertos` presets.
  - Remove `at_start_l021*` entries from `CMakePresets.json`, rename `project(...)` in `CMakeLists.txt`, and trim demo logic in `app/` as needed.
  - Run `python3 tools/check.py ci` to verify the cleaned project builds and passes all tests.

## 4. Mandatory Verification Gates
Run and pass both gates before completing any change:
- `python3 tools/check.py all` (format check + layered DAG boundary + `clang-tidy` across all eligible presets)
- `python3 tools/check.py ci` (full `-DENABLE_WERROR=ON` build & test matrix auto-discovered from `CMakePresets.json`)
