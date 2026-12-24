# Architecture & Structural Invariants

## 1. Layered `#include` DAG & Ownership

```text
targets/<t>/        ──> bsp/keel_bsp.h, [bsp/bsp_*.h], [bsp/boards/<board>/board.h], [bsp/mcu/common/], [middleware/], [drivers/], core/, [native RTOS if enabled]
middleware/         ──> drivers/, core/                               (middleware/rtos/ may use native RTOS)
drivers/            ──> core/
bsp/keel_bsp.h      ──> core/                                         (minimal core hardware contract; zero SDK/drivers)
bsp/bsp_*.h         ──> drivers/, core/, bsp/keel_bsp.h               (product board contracts; zero vendor SDKs)
bsp/boards/<board>/ ──> bsp/*.h, bsp/boards/common/, drivers/, bsp/mcu/<mcu>/, core/, [bsp/rtos/] (never targets/* or sibling boards; board.h may expose MCU pin macros)
bsp/mcu/<mcu>/      ──> bsp/keel_bsp.h, bsp/mcu/common/, core/, third_party/ (never targets/* or bsp/boards/*)
bsp/rtos/<rtos>/    ──> bsp/keel_bsp.h, core/, third_party/
core/               ──> C17 freestanding headers, core/, generated fw_meta_gen.h (zero hardware, ISA, RTOS, or SDK assumptions)
```

- **Namespace ownership**:
  - `keel_*` / `KEEL_*` identifies core infrastructure (`core/*`, `bsp/keel_bsp.h`).
  - `demo_*` identifies disposable reference targets/boards compiled only by `demo_*` presets. Non-`demo_*` files never `#include` any `demo_*` header (verified in `~100 ms` by `python3 tools/check.py arch`).
- **Flat layout & read-only dependencies**: `.h` and `.c` live side-by-side (never split `include/`/`src/`) and use repo-root paths (`#include "<layer>/<file>.h"`). `drivers/` and `middleware/` support domain subdirectories (e.g., `drivers/sensor/imu.c`) when module count grows; `*_ops_t` contracts consumed by `middleware/` and implemented by `bsp/` belong in `drivers/`. `bsp/mcu/common/` hosts architecture-family common kits (downstream Tier 1 extension patterns: [bsp/README.md](../bsp/README.md)). Board-local headers (`board.h`, `board_memmap.h`), MCU common/SDK headers and native RTOS headers may be included unqualified through target-scoped include paths. `third_party/` submodules are strictly read-only, included as `SYSTEM`, and compiled with `-w`.

## 2. Two-Zone OS Boundary & Concurrency Idioms

`keel` rejects heavy OSAL wrappers that duplicate or cripple native RTOS capabilities:

- **Zone A** (`core/`, `drivers/`, portable `middleware/`): Strictly OS- and hardware-agnostic. Never includes RTOS or vendor SDK headers; relies only on `core/` data structures and the 5 timebase/IRQ primitives declared in `core/port.h` (`keel_irq_save`, `keel_irq_restore`, `keel_wfi_from_irq_disabled`, `keel_tick_ms`, `keel_delay_ms`), which `bsp/` implements at link time.
- **Zone B** (RTOS-enabled `targets/<t>/`, `middleware/rtos/`, and RTOS board modules): Calls native RTOS static APIs (`xTaskCreateStatic`, `xQueueCreateStatic`, `xTaskNotifyWait`, `xSemaphoreCreateMutexStatic`) directly. Baremetal targets, `core/`, and `drivers/` cannot compile native RTOS headers; portable `middleware/` RTOS includes are restricted to `middleware/rtos/` by the arch gate, which stays a fast include/ownership check instead of parsing `target.cmake`.

Standard solutions for real embedded concurrency without an `osal_mutex` / `osal_sem` layer:
1. **Bus Sharing & Async DMA/IRQ Transfers (`drivers/*_ops_t`)**: Keep device drivers passive and synchronous (e.g., `ops->xfer(ctx, tx, rx, len, timeout_ms)`). The `bsp/` implementation performs bounded polling/WFI on baremetal or `ulTaskNotifyTake()` on FreeRTOS (if a task waits on both external events and notification-based BSP DMA, isolate indices via `configTASK_NOTIFICATION_ARRAY_ENTRIES >= 2` + `ulTaskNotifyTakeIndexed()` or use a static binary semaphore). Multi-device bus serialization belongs either to a single-owner Zone B service task (preferred) or a physical-bus lock inside `bsp_spi_bus.c`—never inside individual chip drivers.
2. **ISR-to-Task Streams, DeepSleep & Short Critical Sections**: Use lock-free SPSC `core/ringbuf.h` (supporting 2-segment `memcpy` and zero-copy linear DMA spans with ARMv6-M-safe load/store atomics) or `keel_irq_save()` / `keel_irq_restore()`. ISRs above RTOS syscall priority (e.g., `BASEPRI` Pri-0 on CM3+) never invoke RTOS APIs, `keel_tick_ms()`, or `KEEL_LOG_*` (read a hardware timer directly instead). `keel_wfi_from_irq_disabled()` is for clock-preserving shallow Sleep; DeepSleep/STOP must keep IRQs masked inside `bsp/` until clocks and tick compensation (`cortex_m_systick_advance()`) complete.
3. **Shared Stateful Middleware**: Prefer single-task ownership in Zone B. Where direct multi-task calls are essential (e.g., `core/log.h`), expose optional `lock_fn` / `unlock_fn` hooks (`NULL` on baremetal; bypassed automatically in single-core fault/panic mode).

## 3. Target Autonomy, Multi-Firmware Repositories & Host Verification

- **Target-owned `main(void)`**: Every `targets/<t>/main.c` owns `int main(void)` directly—preserving cycle-0 hardware control for fast low-power wakeup, actuator safe-off, or RTOS startup. Each `targets/<t>/target.cmake` declares its own `KEEL_TARGET_VERSION` (independent of `keel`'s baseline and hardware revision; see [core/README.md](../core/README.md)), one explicit runtime (`baremetal` or `freertos`), compile-time log level (`NONE` compiles out `core/log.c` with no-op inline stubs; plus optional `KEEL_TARGET_LOG_LINE_SIZE` to trim stack on small-SRAM MCUs), diagnostic channel (`rtt`, `uart`, or `none`), stack-frame limit, optional `KEEL_TARGET_LIBS` (e.g., `m`), and explicit `drivers/` / `middleware/` source whitelists (layer-relative entries: `foo` maps to `<layer>/foo.c`). `targets/<A>/` never includes `targets/<B>/`.
- **Multi-firmware builds without protocol lock-in**: A repository may define independent `targets/boot/` and `targets/app/` executables built via separate `CMakePresets.json` entries. They share physical partition constants through the board's `board_memmap.h` and preserve crash diagnostics across resets via top-of-SRAM `.ram_fault`, while choosing their own boot/OTA image format (e.g., MCUboot or custom product headers).
- **Non-invasive host testing (`host_tests*`)**: Host presets set no `KEEL_BOARD` and do **not** compile embedded `main(void)` firmware loops as fake CLI binaries. They build `keel_core` and `tests/` executables against the test-owned POSIX port (`tests/keel/host_port.c`) using `keel_add_host_test(<name> [FREERTOS] SRCS ... DRIVERS ... MIDDLEWARE ... LIBS ...)` (guard `FREERTOS` / `middleware/rtos/*` tests with `if(KEEL_HOST_FREERTOS)`) to run unit, sanitizer (ASan/UBSan/TSan), and FreeRTOS POSIX concurrency suites under `ctest`.

## 4. Memory Layout SSOT & Physical Safety Envelope

- **Target envelope**: 32-bit flat-address-space MCUs (`CHAR_BIT == 8`), ISO C17 (`CMAKE_C_EXTENSIONS OFF`; GCC/Clang type-trait builtins confined to the `core/types.h` array guard), C++17 header compatibility, reproducible path mapping (`-fmacro-prefix-map` / `-fdebug-prefix-map` for source and build paths), and static allocation only.
- **Zero dynamic heap by linker physics**: Embedded targets reject `malloc`, `calloc`, `realloc`, `free`, and newlib reentrant `_malloc_r`, `_calloc_r`, `_realloc_r`, `_free_r` at link time via `-Wl,--wrap`, backed by a fatal `_sbrk` trap. This intentionally rejects heap-backed newlib-nano `snprintf`/`vsnprintf` — products needing general buffer formatting should use small domain encoders in `middleware/` or a zero-heap C99 formatter (e.g., `nanoprintf`) in `third_party/` rather than weakening `--wrap`.
- **C-preprocessed native `.ld.S`**: Boards declare physical Flash/RAM bounds and slots once in `board_memmap.h` (shared between C17 `_Static_assert` checks and `board.ld.S` preprocessing), preserving full native linker control (`ITCM`/`DTCM`/`CCM`/DMA) while pinning `._stack` at RAM bottom and `.ram_fault` at top of physical SRAM. Linker construction details and `ASSERT` invariants are specified in [bsp/README.md](../bsp/README.md).
