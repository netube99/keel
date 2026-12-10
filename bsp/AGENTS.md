# bsp/AGENTS.md — MCU, Board & RTOS Porting Contract

Read this before adding or modifying anything under `bsp/mcu/`, `bsp/boards/`, `bsp/rtos/`, or linker scripts.

## 1. MCU Port (`bsp/mcu/<mcu>/`)

- **Strict Target-Scoped Isolation**: Never call global `add_compile_definitions()` or `add_compile_options()`.
  - Define `keel_arch_flags INTERFACE` with pure CPU ISA/ABI/section flags, link flags (`--gc-sections`, `--fatal-warnings`, `--print-memory-usage`, `--build-id=sha1`), and `keel_repro_flags`.
  - Wrap read-only `third_party/<sdk>` in a `STATIC` library with `SYSTEM PUBLIC` includes, `PRIVATE -w`, and `KEEL_MCU_PART` scoped `PUBLIC` only to the SDK target. Expose only `${BOARD_DIR}/cfg/sdk` (never `${BOARD_DIR}`) for vendor config headers.
  - Define `keel_mcu` as an `OBJECT` library (so startup/ISR symbols bind cleanly) linking `PUBLIC <sdk> keel_core` and `PRIVATE keel_arch_flags project_warnings`.
- **No Vendor Codegen Backdoors**: Generate vendor GUI projects only under untracked `tmp/`; distill minimal verified init sequences into BARR-C:2018-compliant `bsp/` code.
- **Opt-In Common Kits (`bsp/mcu/common/`)**: Flat, prefix-grouped kits (`cortex_m*`, `newlib_noheap*`, `segger_rtt*`). None are mandatory for non-matching ISAs/toolchains.
  - **Cortex-M**: Include `cortex_m.cmake` and call `keel_mcu_add_cortex_m(CMSIS_HEADER "<dev>.h")`; implement `bsp_cpu_clock_hz()` and call `cortex_m_systick_init()`. If read-only `SystemInit()` clobbers `SCB->VTOR`, wrap it via `-Wl,--wrap=SystemInit` in `keel_mcu`.
  - **Other 32-bit C17 ISAs**: Implement the 6 `core/osal_port.h` hooks, timebase, and fault persistence inside `bsp/mcu/<mcu>/` (promote to `bsp/mcu/common/` only when >=2 MCU families share it).
  - **Zero-Heap Newlib**: Include `newlib_noheap.cmake` and link `keel_newlib_noheap` (`KEEL_LINK_REJECT_HEAP=ON` rejects direct `malloc`/`calloc`/`realloc`/`free` at link time; `_sbrk()` calls `bsp_fatal(KEEL_ERR_NO_MEM)`).
- **Hardware Robustness**: Clock init falls back to internal oscillator on crystal timeout; all register waits have bounded timeouts; `bsp_emergency_write()` is tick-ISR-free; Standby-persistent `bsp_boot_token_*` maps to battery-backed registers (`token` + `~token`).

## 2. Board Port (`bsp/boards/<board>/`)

- Use helpers in `cmake/keel_board_helpers.cmake` and `cmake/keel_memory_map.cmake` (`keel_board_setup_rev`, `keel_memory_map_resolve`, `keel_board_setup_rtos`, `keel_board_setup_diag`).
- Declare physical Flash/RAM bounds, retained regions, and `EXEC` slots with `FW_ID` in `memory_map.cmake`; keep generated `keel_memory_map.h` (`KEEL_MEM_LOOKUP_EXEC_SLOT`) `PRIVATE` to `keel_board`.
- Compose `keel_board` (`OBJECT` library) from minimal `board_core.c` (zero App peripheral ISRs) plus only the modules in `KEEL_BOARD_MODULES`. Standalone boards automatically get weak `bsp_boot_*` stubs from `bsp/bsp_boot_weak.c`.
- Never call `add_executable()` in `board.cmake`. Export `keel_board`, `BOARD_MAIN_SRC` (calling `core/entry.h`), and `keel_board_configure_executable(<target>)` (linker flags, `LINK_DEPENDS`, `keel_configure_firmware_artifacts`). Place third-party configs strictly under `cfg/{sdk,freertos,rtt}/`.
- Keep `bsp/bsp*.h` hardware-free and mirror any contract additions in `bsp/boards/host_sim/`. Non-standalone flash targets must default to sector erase so flashing an app never erases the bootloader.

## 3. Linker Script (`.ld`) Invariants

1. `INCLUDE keel_memory_regions.ld` (and `INCLUDE keel_cortex_m_sections.ld` on standard Cortex-M boards); assert VTOR alignment and `.isr_vector` size `<= _keel_fw_info_offset`.
2. Pin `.fw_info` at `ORIGIN(FLASH) + _keel_fw_info_offset` with `KEEP(*(.fw_info))` and `KEEP(*(.note.gnu.build-id))`.
3. Export `_sram_start`/`_sram_end` from usable `RAM`, place `._stack (NOLOAD)` at the **bottom** of `RAM`, and pin 32-byte-aligned `.ram_handoff` / `.ram_fault` at the **top** of SRAM.
4. Declare explicit `PHDRS` (`text` R|X, `data` R|W) to satisfy `-Wl,--fatal-warnings`.

## 4. Faults, IRQs & RTOS Tuning

- Boot inspects faults non-destructively (`bsp_peek_fault()`); only the target App consumes and clears (`bsp_last_fault()`). Override weak `bsp_fault_emergency_hook()` on safety-critical boards to disable actuators before fault reset.
- Hard real-time ISRs (priority `< configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`) must never call RTOS/`osal_*_from_isr` APIs; communicate via lock-free `core/ringbuf.h` or double-buffering.
- Put board-specific FreeRTOS overrides in `bsp/boards/<board>/cfg/freertos/freertos_port_cfg.h`; never edit shared `bsp/rtos/freertos/FreeRTOSConfig.h` for board settings.
