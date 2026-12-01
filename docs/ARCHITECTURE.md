# Architecture & Evolution Guide

## 1. Design Philosophy

This firmware skeleton (`keel`) is designed for **restrained engineering** without heavy RTOS framework lock-in:

1. **Libraries over Frameworks**: Vendor SDKs, CMSIS, and external packs live in `third_party/` as strictly read-only dependencies. Startup and control flow belong to this repository.
2. **Compile-Time over Run-Time**: No dynamic device trees, string device lookups, or `malloc` registries. Hardware topology and peripheral instances are bound via static `const` descriptors.
3. **6-Layer Flat Unidirectional DAG**:
   ```text
   app/         ──┬──> bsp/bsp.h (board contract)
                  ├──> middleware/
                  ├──> drivers/
                  ├──> hal/
                  └──> core/

   middleware/  ──> drivers/, hal/, core/
   drivers/     ──> hal/ ──> core/

   bsp/bsp.h           ──> drivers/, core/
   bsp/boards/<board>/ ──> bsp/bsp.h, drivers/, bsp/mcu/<mcu>/, core/
   bsp/mcu/<mcu>/      ──> hal/, core/, third_party/
   bsp/rtos/<rtos>/    ──> hal/, core/, third_party/
   ```
   - `core/` has **zero** hardware or OS dependencies (C17 stdlib only).
   - `hal/` defines hardware peripheral contracts (`gpio.h`, `time.h`, `uart.h`) and passive OSAL primitives (`osal.h`: critical section, tick, delay, mutex, semaphore), depending only on `core/`.
   - `drivers/` implements chip-independent, **strictly passive** external/on-board device drivers (e.g., `led.h`/`led.c`), depending only on `hal/` and `core/`. Drivers must **never** include RTOS headers or spawn background tasks.
   - `middleware/` implements stateful, reusable software subsystems (e.g., thread-safe static KV store `kv.h`/`kv.c`, filesystems, protocol stacks), depending only on `drivers/`, `hal/`, and `core/`. Portable standalone libraries under `third_party/<lib>/` (zero MCU/RTOS dependency) may be exposed to `middleware/` adapters via CMake `SYSTEM` include directories behind an opt-in CMake option, provided they compile and pass tests on `host_sim`.
   - **Two-Zone OS Boundary**:
     - **Zone A (Always OS-agnostic)**: `core/`, `hal/`, `drivers/`, and portable `middleware/*.{c,h}` must **never** `#include` any vendor SDK, RTOS (`FreeRTOS.h`), raw `third_party/...` path, or concrete `bsp/mcu/` / `bsp/boards/` / `bsp/rtos/` header.
     - **Zone B (RTOS-native in FreeRTOS projects)**: `app/` (and opt-in `middleware/rtos/` for active RTOS-only stacks such as 4G LTE AT/URC engines) may directly `#include` native FreeRTOS headers (`FreeRTOS.h`, `task.h`, `queue.h`, `event_groups.h`, `stream_buffer.h`, `timers.h`) when `KEEL_OSAL_BACKEND=freertos`, while remaining **strictly forbidden** from including any vendor SDK, `bsp/mcu/`, `bsp/boards/`, or raw `third_party/...` header.
     - Vendor-SDK-bundled or hardware-coupled stacks (e.g., vendor lwIP + EMAC drivers) belong in `bsp/boards/<board>/` or `bsp/mcu/<mcu>/` behind a narrow `bsp/bsp.h` contract.
   - `bsp/` is the sole hardware-aware boundary, split orthogonally into reusable MCU ports (`bsp/mcu/<mcu>/`) and board assembly (`bsp/boards/<board>/` + `revs/`).
4. **Flat Layout**: Each layer keeps `.h` and `.c` side-by-side without redundant `include/<mod>/` + `src/` nesting or per-module `CMakeLists.txt`. Headers are included via repository-root paths (e.g., `#include "core/log.h"`, `#include "hal/gpio.h"`, `#include "drivers/led.h"`, `#include "bsp/bsp.h"`).

## 2. Four-Stage Startup Sequence

`app_run()` enforces a deterministic 4-stage initialization sequence:

1. **Stage 1 (`bsp_stage1_early_init`)**: Clock tree, monotonic 1 ms timebase, early memory/watchdog setup.
2. **Stage 2 (`bsp_stage2_diag_init`)**: Diagnostic UART & `core/log.h` sink ready; logs embedded `fw_info_t` metadata.
3. **Stage 3 (`bsp_stage3_device_init`)**: Board/external devices (`drivers/`) initialized and self-checked.
4. **Stage 4 (`app_run` loop)**: Application state and periodic loop / scheduler start.

## 3. Build & Artifact Governance

- Every target isolates its build tree under `build/<board>_<rev>/`.
- `cmake/fw_meta.cmake` injects `fw_meta_gen.h` (Board, PCB Rev, Git short hash, Dirty flag, Build type, UTC timestamp) into `core/fw_info.c`, linked into the fixed `.fw_info` flash section.
- Embedded targets produce standardized `<board>_rev<rev>_<hash>[-dirty].{elf,bin,hex,map}` artifacts plus a Berkeley size report.

## 4. Long-Term Evolution Rules (Anti-Erosion)

### Capability Placement
- Zero-dependency language/project primitives (types, errors, assert, log, ringbuf) -> `core/`
- Stateful, reusable software subsystems & third-party middleware adapters (e.g., `kv`, filesystems, protocol stacks) -> `middleware/` (depends only on `drivers/`, `hal/`, `core/`)
- Chip-independent external device drivers -> `drivers/` (depends only on `hal/`, `core/`)
- Cross-project generic peripherals -> carefully extend `hal/` and implement in `bsp/mcu/<mcu>/`
- Tightly-coupled or hard-real-time peripherals -> narrow contract in `bsp/bsp.h`, implemented in `bsp/boards/<board>/` or `bsp/mcu/<mcu>/` with static symbol binding and explicit ISR ownership

### Hardware & OS Iteration
- **PCB Revision**: Never duplicate a board directory; add `bsp/boards/<board>/revs/rev_X_Y.h` and switch via `-DBOARD_REV=X_Y`.
- **New Board on Existing MCU**: Add `bsp/boards/<new_board>/` and include the existing `bsp/mcu/<mcu>/mcu.cmake`.
- **New MCU Family**: Add `bsp/mcu/<new_mcu>/` and place the vendor SDK in `third_party/` (read-only submodule); `app/`, `middleware/`, `core/`, `hal/`, and `drivers/` remain untouched.
- **Baremetal -> RTOS**: Select `-DKEEL_OSAL_BACKEND=freertos` (or initialize a FreeRTOS-only project via `tools/init_project.py --keep-rtos`). `core/`, `hal/`, `drivers/`, and portable `middleware/` remain untouched via passive `hal/osal.h`; `app/` (and opt-in `middleware/rtos/`) may use native FreeRTOS APIs directly while still testing under `host_sim_freertos`.
- **Hard Real-Time ISR Priority Contract (Cortex-M3/M4F/M33)**:
  - Priority `0 .. (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY - 1)`: Hard real-time ISRs (e.g., FOC PWM/ADC fast loop, hardware overcurrent) — **zero** FreeRTOS or `osal_*_from_isr` calls; communicate with slow tasks via lock-free double-buffering or `core/ringbuf.h`.
  - Priority `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY .. lowest`: RTOS-aware ISRs (DMA, UART, EMAC, DRDY) — may call `osal_sem_give_from_isr` or native FreeRTOS `FromISR` APIs.

### Automated Architectural Gates
1. `host_sim` and `host_sim_freertos` **must compile and run cleanly on every commit** with `-DENABLE_WERROR=ON` as automated zero-coupling and concurrency guardrails for `app/`, `middleware/`, `core/`, `hal/`, and `drivers/`.
2. `python3 tools/check.py all` **must pass with zero warnings/errors** (enforcing BARR-C:2018 formatting, `clang-tidy` static analysis, and unidirectional `#include` DAG isolation).
3. `third_party/` **must remain strictly read-only**; external headers are included as `SYSTEM`, and vendor sources are never formatted or patched in place.
