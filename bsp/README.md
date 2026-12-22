# bsp/README.md — MCU, Board, RTOS & Linker Porting Contract

Read this before adding or modifying files under `bsp/mcu/`, `bsp/boards/`, `bsp/rtos/`, or linker scripts.

## 1. Contract Headers (`bsp/*.h`)

- `core/port.h` & `core/assert.h` (declared in `core/`, **implemented by `bsp/`** as link-time contracts so `core/` and `drivers/` never include `bsp/`): the 5 IRQ/tick primitives (`keel_irq_save`, `keel_irq_restore`, `keel_wfi_from_irq_disabled`, `keel_tick_ms`, `keel_delay_ms`) and `keel_assert_fail()`. A missing implementation is a link error—no weak defaults, no runtime registration.
- `bsp/keel_bsp.h`: **Core hardware contract for targets** — clock init, watchdog, reset cause (`keel_bsp_reset_cause_bits()` + `keel_bsp_reset_reason()`, including `KEEL_RESET_BOR`), blocking diagnostic & ISR-free emergency write, `.ram_fault` crash blackbox (`peek_fault` / `last_fault` / weak `fault_emergency_hook`), and `fatal`. Depends strictly on `core/` (never `drivers/`, vendor SDKs, or `demo_*`).
- `bsp/bsp_<domain>.h`: **Product board hardware contracts** (e.g., PWM drive, CAN, SPI bus, indicator GPIOs) — free of vendor SDK headers; may reference `core/` and `drivers/` (never `middleware/`; place shared `*_ops_t` contracts in `drivers/`). Simple board GPIOs belong directly in `bsp` functions rather than ceremonial `drivers/*_ops_t` wrappers.

## 2. MCU Port & Common Kits (`bsp/mcu/`)

- **Target-Scoped CMake Only**: Never call global `add_compile_definitions()` or `add_compile_options()`.
  - Export `keel_arch_flags` (`INTERFACE`) with CPU ISA/ABI flags, `--gc-sections`, `--fatal-warnings`, `--print-memory-usage`, `--build-id=sha1`, and `keel_repro_flags`.
  - Wrap read-only `third_party/<sdk>` in a `STATIC` library with `SYSTEM PUBLIC` includes, `PRIVATE -w`, and `${KEEL_BOARD_DIR}/cfg/sdk` (never `${KEEL_BOARD_DIR}` root).
  - Build `keel_mcu` as an `OBJECT` library so startup vectors and strong ISR overrides bind reliably without `--whole-archive` pitfalls.
- **Chip vs Board Split**: Keep chip-intrinsic logic in `bsp/mcu/<mcu>/` (parameterized clock init with internal-oscillator fallback on crystal timeout, reset-register decoding, watchdog, peripheral helpers). Never hardcode board pinouts or crystal frequencies in `bsp/mcu/`.
- **Opt-In Common Kits (`bsp/mcu/common/`)**: Include only kits compiled by active presets—e.g., Cortex-M fault blackbox (`cortex_m_fault.c`), atomic VTOR/MSP jump primitive (`cortex_m_jump.c`), Cortex-M IRQ/WFI (`cortex_m_port.c`) and baremetal SysTick (`cortex_m_systick.c`, with `cortex_m_systick_advance()` for DeepSleep compensation or `NO_SYSTICK` in `keel_mcu_add_cortex_m()` for custom tickless timers), and `newlib_noheap` (`-Wl,--wrap` on both `malloc/calloc/realloc/free` and `_malloc_r/_calloc_r/_realloc_r/_free_r`, plus `_sbrk` fatal trap). On Cortex-M0+, audit post-GC `firmware.elf` with `arm-none-eabi-nm` for accidental `__aeabi_u?ldivmod` pulls from vendor SDKs.

## 3. Board Port, `.ld.S` Preprocessing & Linker Invariants (`bsp/boards/`)

- **Board Layout, Optional Modules & Shared Family Code**:
  - Board-private config subdirectories follow `cfg/sdk/`, `cfg/freertos/`, and `cfg/rtt/`.
  - Declare optional board modules via `KEEL_BOARD_MODULE_NAMES` in `board.cmake` and opt in per target via `KEEL_TARGET_BOARD_MODULES` (each `<mod>` compiles `${KEEL_BOARD_DIR}/bsp_<mod>.c`).
  - Multi-revision board families may share common board code in `bsp/boards/common/` (`bsp/boards/<board>/` → `bsp/boards/common/` is permitted; reverse or `targets/` direct includes are rejected).
- **Single Source of Truth (`board_memmap.h` + `board.ld.S`)**:
  - Define physical memory bounds and optional firmware slots in `board_memmap.h` using `KEEL_ADDR(x)` (`x` when `#ifdef __LINKER__`, `(x##U)` in C so GNU `ld` never chokes on `U` suffixes).
  - Guard C17 `_Static_assert` alignment, VTOR, and non-overlap checks under `#ifndef __LINKER__`.
  - Preprocess `board.ld.S` via `${CMAKE_C_COMPILER} -E -P -x c -D__LINKER__` (with `-I${CMAKE_SOURCE_DIR}` plus `KEEL_BOARD_LD_INCLUDES` and `-MD -MF` `DEPFILE` tracking) and attach the generated `.ld` to `LINK_DEPENDS` on the firmware target so `board_memmap.h` edits always relink. `cortex_m_sections.ld.inc` natively places `*(.ramfunc*)` inside `.data` (copied automatically at startup, zero overhead when unused) and supports `#define KEEL_LD_EXTRA_PHDRS_INC "phdrs.ld.inc"` (for multi-memory-domain load segments such as ITCM) plus `#define KEEL_LD_EXTRA_SECTIONS_INC "extra.ld.inc"` before `.ram_fault` for custom DMA/ITCM/CCM sections.
- **Mandatory Linker Script Invariants**:
  1. Keep `.fw_info` (`KEEP(*(.fw_info))`) and `KEEP(*(.note.gnu.build-id))` in Flash; declare explicit `PHDRS` (`text` R|X, `data` R|W). Anchor `.data` with a zero word and align its end to 32 B so no-data images (e.g., boot) still emit a non-empty RW segment, and bind `(NOLOAD)` sections (`.noinit`, `.bss`, `._stack`, `.ram_fault`, and board `extra_sections.ld.inc` `NOLOAD` regions) to `:NONE` so they never inherit `.data`'s Flash LMA.
  2. Export `_sram_start`/`_sram_end`, place `._stack (NOLOAD)` at the **bottom** of usable RAM so stack overflow triggers an immediate HardFault instead of corrupting `.bss`/`.data`, and pin 32-byte-aligned `.ram_fault (NOLOAD)` at the **top** of physical SRAM (`PHYS_RAM_ORIGIN + PHYS_RAM_SIZE - FAULT_RAM_SIZE`).
  3. Enforce critical invariants directly via `.ld` `ASSERT(...)` (e.g., `HardFault_Handler != Default_Handler`, `.ram_fault` 32-byte alignment and non-zero size, vector-table alignment).

## 4. Fault Safety & RTOS Integration (`bsp/rtos/`)

- **Actuator Safe-Off**: Override weak `keel_bsp_fault_emergency_hook()` on power/motion boards to shut down PWM/actuators immediately inside `HardFault_Handler` / `KEEL_ASSERT` before fault logging or reset.
- **High-Tier Cohort Contracts (D-Cache, Armv8-M & Dual-Core AMP)**: Extend via zero-cost seams (`KEEL_LD_EXTRA_*_INC`, `KEEL_FREERTOS_PORT_*`, weak hooks, `bsp/boards/common/`) rather than speculative `#if` branches in `bsp/mcu/common/` (`AGENTS.md §2.6`):
  - **D-Cache (CM7/M55/M85, RV32+D$)**: Map 32 B-aligned `RAM_FAULT` (and DMA/shared IPC buffers) as Non-Cacheable/Write-Through in MPU so `NVIC_SystemReset()` never discards dirty crash records; clean/disable D-Cache, I-Cache, and MPU in `boot` before calling `cortex_m_jump_to_image()`.
  - **Armv8-M (`CM33`/`CM55`/`CM85`)**: Bind `MSPLIM` to `_sstack`, clear `MSPLIM`/`PSPLIM` before `cortex_m_jump_to_image()`, and alias `SecureFault_Handler` to `HardFault_Handler` in MCU startup.
  - **Dual-Core AMP**: Split cores as sibling boards (`bsp/boards/<board>_<core>/`) sharing `bsp/boards/common/` memmap/pin SSOT; keep shared IPC SRAM `NOLOAD` (`:NONE`) and zeroed only by the primary core before releasing the secondary core.
- **Single-Source FreeRTOS Timebase & Custom Ports**: FreeRTOS owns `SysTick_Handler` directly in RTOS builds. Convert `xTaskGetTickCountFromISR()` to milliseconds using 32-bit compile-time constant ratios (supporting non-1000 Hz tick rates without 64-bit software division). Never invoke blocking RTOS primitives (including `keel_delay_ms()`) before `vTaskStartScheduler()`—defer driver init that requires delays to an initialization task. New MCUs/ISAs (e.g., `ARM_CM7`, `ARM_CM33_NTZ`, `RISC-V`) plug into `bsp/rtos/freertos/freertos.cmake` without editing `bsp_infra` by setting `KEEL_FREERTOS_PORT_SRCS` and `KEEL_FREERTOS_PORT_INC` in `mcu.cmake` and placing port overrides (e.g., `configCPU_CLOCK_HZ`, `configUSE_TICKLESS_IDLE`, CM3+ `configPRIO_BITS` / `configMAX_SYSCALL_INTERRUPT_PRIORITY` / `vPortSVCHandler` mappings) in `bsp/boards/<board>/cfg/freertos/freertos_port_cfg.h`. On CM3+ FreeRTOS, call `NVIC_SetPriorityGrouping(0)` before starting the scheduler, keep above-syscall ISRs free of `keel_tick_ms()`/`KEEL_LOG_*`, and route `MemManage`/`BusFault`/`UsageFault` to `HardFault_Handler` if `SHCSR` enables them. Place downstream cross-toolchains in `cmake/toolchains/`.
