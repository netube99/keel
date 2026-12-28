# bsp/README.md — MCU, Board, RTOS & Linker Porting Contract

Read this before adding or modifying files under `bsp/mcu/`, `bsp/boards/`, `bsp/rtos/`, or linker scripts.

## 1. Contract Headers (`bsp/*.h`)

- `core/port.h` & `core/assert.h` (declared in `core/`, **implemented by `bsp/`** as strong link-time contracts; a missing implementation is a link error, no weak defaults): the 5 IRQ/tick primitives (`keel_irq_save`, `keel_irq_restore`, `keel_wfi_from_irq_disabled`, `keel_tick_ms`, `keel_delay_ms`) and `keel_assert_fail()`.
- `bsp/keel_bsp.h`: **core hardware contract for targets** — clock init, watchdog, reset cause, blocking diagnostic & ISR-free emergency write, `.ram_fault` crash blackbox (`peek_fault` / `last_fault` / weak `fault_emergency_hook`), and `fatal`. Depends strictly on `core/` (never `drivers/`, vendor SDKs, or `demo_*`).
- `bsp/bsp_<domain>.h`: **product board hardware contracts** — free of vendor SDK headers; may reference `core/` and `drivers/` (never `middleware/`; put shared `*_ops_t` contracts in `drivers/`). Simple board GPIOs belong directly in `bsp` functions rather than ceremonial `*_ops_t` wrappers.

## 2. MCU Port & Common Kits (`bsp/mcu/`)

- **Target-scoped CMake only**: never call global `add_compile_definitions()`/`add_compile_options()`. Export `keel_arch_flags` with CPU ISA/ABI flags, `--gc-sections`, `--fatal-warnings`, `--print-memory-usage`, `--build-id=sha1`, and `keel_repro_flags`. Wrap read-only `third_party/<sdk>` in a `STATIC` library with `SYSTEM PUBLIC` includes, `PRIVATE -w`, and board `cfg/sdk/` includes. Build `keel_mcu` as an `OBJECT` library so strong ISR overrides bind without `--whole-archive`.
- **Chip vs board split**: chip-intrinsic logic lives in `bsp/mcu/<mcu>/`; pinouts, crystal frequencies, and board policy live in `bsp/boards/<board>/`. Never hardcode board data in `bsp/mcu/`.
- **Architecture-family common kits (`bsp/mcu/common/`)**: upstream ships only kits compiled by active upstream presets: Cortex-M fault blackbox, atomic VTOR/MSP jump, IRQ/WFI port, baremetal SysTick (`NO_SYSTICK` in `keel_mcu_add_cortex_m()` omits it for custom tickless timers), SEGGER RTT sink, and `newlib_noheap` (`-Wl,--wrap` on `malloc/calloc/realloc/free` and newlib `_r` variants, plus fatal `_sbrk`; auto-linked when `mcu.cmake` includes `newlib_noheap.cmake`). `newlib_noheap` intentionally rejects heap-backed newlib-nano `snprintf`/`vsnprintf`; keep `--wrap` intact and use a zero-heap formatter or small domain encoders in the product copy.
- **Ownership**: upstream validates only the active QEMU Cortex-M4F baseline. For other cores/ISAs/features, edit your downstream copy in place (modify `bsp/mcu/common/`, add sibling kits, or replace `bsp/mcu/<chip>/`); do not add unbuilt branches or speculative hooks upstream.

## 3. Board Port, `.ld.S` Preprocessing & Linker Invariants

- **Board layout**: board-private config lives in `cfg/sdk/`, `cfg/freertos/`, `cfg/rtt/`. Declare optional board modules with `KEEL_BOARD_MODULE_NAMES` in `board.cmake` and opt in per target with `KEEL_TARGET_BOARD_MODULES` (each `<mod>` compiles `${KEEL_BOARD_DIR}/bsp_<mod>.c`). Boards may define optional `keel_board_add_flash_target(firmware)` for flash targets.
- **Single source of truth (`board_memmap.h` + `board.ld.S`)**:
  - Define physical Flash/RAM bounds and slots in `board_memmap.h` via `KEEL_ADDR(x)` (`x` under `__LINKER__`, `(x##U)` in C); guard C17 `_Static_assert` alignment/non-overlap checks under `#ifndef __LINKER__`.
  - Preprocess `board.ld.S` with `${CMAKE_C_COMPILER} -E -P -x c -D__LINKER__`, `-I${CMAKE_SOURCE_DIR}` + `KEEL_BOARD_LD_INCLUDES`, `-MD -MF` `DEPFILE`, and attach the generated `.ld` to `LINK_DEPENDS` so `board_memmap.h` edits relink.
- **Mandatory linker invariants**:
  1. Keep `.fw_info` and `.note.gnu.build-id` in Flash; declare explicit `PHDRS` (`text` R|X, `data` R|W). Anchor `.data` with a zero word and 32 B end alignment so no-data images still emit a non-empty RW segment; bind `(NOLOAD)` sections (`.noinit`, `.bss`, `._stack`, `.ram_fault`) to `:NONE`. `keel_mcu_add_cortex_m()` enables `-Wl,--orphan-handling=warn` (escalated by `--fatal-warnings`), paired with `cortex_m_sections.ld.inc`, so unmapped vendor sections fail the link immediately. `cortex_m_sections.ld.inc` also provides `KEEL_LD_EXTRA_PHDRS_INC`, `KEEL_LD_CUSTOM_RAMFUNC` (when a board section owns `.ramfunc*`), and `KEEL_LD_EXTRA_SECTIONS_INC` before `.ram_fault` for board/vendor `NOLOAD` sections bound to `:NONE`.
  2. Export `_sram_start`/`_sram_end`; place `._stack (NOLOAD)` at the **bottom** of usable RAM so stack overflow faults before corrupting `.bss`/`.data`; pin 64-byte-aligned `.ram_fault (NOLOAD)` at the **top** of physical SRAM.
  3. Enforce invariants with `.ld ASSERT(...)`: strong `HardFault_Handler`, `.ram_fault` natural alignment/non-empty, vector-table alignment, `_Min_Stack_Size >= 640`, and `_fault_stack_floor == _sstack + 512 <= _estack` matching `cortex_m_fault.c`'s fault-stack rescue reserve.

## 4. Fault Safety & RTOS Integration (`bsp/rtos/`)

- **Actuator safe-off**: override weak `keel_bsp_fault_emergency_hook()` on power/motion boards to shut down PWM/actuators immediately inside `HardFault_Handler`/`KEEL_ASSERT` before fault logging or reset.
- **Active compiled branches only**: any `#if`/CMake branch with executable C/ASM logic or data must compile in an active build or host test. Standard CMSIS capability guards (`__CORTEX_M`, `__FPU_USED`, `__ARM_ARCH_*`) are permitted in common kits; concrete chip part numbers are not.
- **FreeRTOS timebase & port delegation**: FreeRTOS owns `SysTick_Handler` in RTOS builds. `bsp/rtos/freertos/freertos.cmake` provides `keel_freertos_add_port(SRCS ... INC ... [LIBS ...] [POSIX])`; `mcu.cmake` delegates its portable port sources/include paths. For POSIX host tests, `KEEL_HOST_FREERTOS_CFG_DIR` optionally injects a host FreeRTOS config include directory. Core-level macros (`configPRIO_BITS`, `configENABLE_MPU`, vector mappings, `configCPU_CLOCK_HZ`, `configUSE_TICKLESS_IDLE`) live in `cfg/freertos/freertos_port_cfg.h`. Software timers default off (`configUSE_TIMERS=0`, `timers.c` omitted); enabling them is a downstream copy edit adding `timers.c`, `configUSE_TIMERS 1`, and `vApplicationGetTimerTaskMemory()`. Keep blocking RTOS primitives out of pre-scheduler code; on CM3+ FreeRTOS call `NVIC_SetPriorityGrouping(0)` before starting the scheduler and keep above-syscall ISRs free of `keel_tick_ms()`/`KEEL_LOG_*`.
