# bsp/AGENTS.md — MCU, Board & RTOS Porting Contract

Read this before adding or modifying anything under `bsp/mcu/`, `bsp/boards/`, `bsp/rtos/`, or linker scripts.

## 1. Contract Ownership (`bsp/*.h`)

- `bsp/keel_bsp.h` & `bsp/keel_boot.h`: **keel infrastructure contracts** — pure atomic hardware/lifecycle primitives depending strictly on `core/` (never `drivers/` or `demo_*`).
- `bsp/bsp_<domain>.h`: **product custom hardware contracts** (e.g., motor, CAN, sensors) — free of vendor SDK headers; may reference non-demo `drivers/`.
- `bsp/demo_<domain>.h`: **demo-only reference contracts** — isolated to `targets/demo_*` and opt-in `bsp_demo_*.c` board modules; product boards never need to implement them.

## 2. MCU Port (`bsp/mcu/<mcu>/`)

- **Strict Target-Scoped Isolation**: Never call global `add_compile_definitions()` or `add_compile_options()`.
  - Define `keel_arch_flags INTERFACE` with pure CPU ISA/ABI/section flags, link flags (`--gc-sections`, `--fatal-warnings`, `--print-memory-usage`, `--build-id=sha1`), and `keel_repro_flags`.
  - Wrap read-only `third_party/<sdk>` in a `STATIC` library with `SYSTEM PUBLIC` includes, `PRIVATE -w`, and `KEEL_MCU_PART` scoped `PUBLIC` only to the SDK target. Expose only `${BOARD_DIR}/cfg/sdk` (never `${BOARD_DIR}`) for vendor config headers.
  - Define `keel_mcu` as an `OBJECT` library (so startup/ISR symbols bind cleanly) linking `PUBLIC <sdk> keel_core` and `PRIVATE keel_arch_flags project_warnings`.
- **Chip vs Board Responsibility**: Keep chip-intrinsic drivers in `bsp/mcu/<mcu>/` (reset cause register decoding, watchdog peripheral driver, parameterized clock tree init accepting board crystal/PLL settings, UART, and non-standalone backup-domain `keel_boot_token_*`). Never hardcode board crystal frequencies or pinouts inside `bsp/mcu/`.
- **No Vendor Codegen Backdoors**: Generate vendor GUI projects only under untracked `tmp/`; distill minimal verified init sequences into BARR-C:2018-compliant `bsp/` code.
- **Opt-In Common Kits (`bsp/mcu/common/`)**: Flat, prefix-grouped opt-in kits (`<kit>*`); none are mandatory for non-matching ISAs or toolchains.
  - **Cortex-M**: Call `keel_mcu_add_cortex_m(CMSIS_HEADER "<device>.h")` in `mcu.cmake` (provides OSAL IRQ/WFI, 1 ms SysTick, fixed-RAM fault persistence, and non-standalone jump trampoline). Implement `keel_bsp_cpu_clock_hz()` and initialize SysTick. If read-only `SystemInit()` clobbers `SCB->VTOR`, wrap it via `-Wl,--wrap=SystemInit` in `keel_mcu`.
  - **Other 32-bit C17 ISAs**: Implement the `core/keel_osal_port.h` hooks, timebase, and fault persistence inside `bsp/mcu/<mcu>/` (promote to `bsp/mcu/common/` only when >=2 MCU families share it).
  - **Zero-Heap Newlib**: Link `keel_newlib_noheap` on newlib toolchains (`KEEL_LINK_REJECT_HEAP=ON` rejects direct `malloc`/`calloc`/`realloc`/`free` at link time; `_sbrk()` calls `keel_bsp_fatal(KEEL_ERR_NO_MEM)`).
- **Hardware Robustness**: Clock init falls back to internal oscillator on crystal timeout; all register waits have bounded timeouts; `keel_bsp_emergency_write()` is tick-ISR-free; Standby-persistent `keel_boot_token_*` maps to battery-backed registers (`token` + `~token`) and compiles only in non-standalone builds.

## 3. Board Port (`bsp/boards/<board>/`)

- Use the shared board and memory-map helpers under `cmake/` (`keel_board_setup_rev`, `keel_memory_map_resolve`, `keel_board_setup_rtos`, `keel_board_setup_diag`, `keel_board_compose_sources`).
- Declare physical Flash/RAM bounds, retained regions, and `EXEC` slots (`SLOT_ID` unique per physical slot; `FW_ID` may repeat for homogenous A/B OTA) in `memory_map.cmake`; keep generated `keel_memory_map.h` (`KEEL_MEM_LOOKUP_EXEC_SLOT`) `PRIVATE` to `keel_board`.
- Compose `keel_board` (`OBJECT` library) from minimal `board_core.c` (board crystal config, `keel_bsp_clock_init`, optional `keel_boot_pre_jump_hook`/`keel_boot_pre_reboot_hook`, zero App peripheral ISRs) plus only the modules in `KEEL_BOARD_MODULES`.
- On Cortex-M boards, call `keel_board_add_cortex_m_boot()` on `keel_board` — it automatically compiles shared `cortex_m_boot.c` only in non-standalone builds, while standalone builds link weak `keel_boot_*` defaults with zero overhead or backup-register side effects.
- Never call `add_executable()` in `board.cmake`. Export `keel_board`, `BOARD_MAIN_SRC` (calling `core/entry.h`), and `keel_board_configure_executable(<target>)`. Place third-party configs strictly under isolated `cfg/<component>/` subdirectories.
- Keep `bsp/*.h` hardware-free and mirror any `keel_bsp.h` / `keel_boot.h` contract additions in `bsp/boards/host_sim/`. Non-standalone flash targets must default to sector erase so flashing an app never erases the bootloader.

## 4. Linker Script (`.ld`) Invariants

1. `INCLUDE keel_memory_regions.ld` (and `INCLUDE keel_cortex_m_sections.ld` on standard Cortex-M boards); assert VTOR alignment and `.isr_vector` size `<= _keel_fw_info_offset`.
2. Pin `.fw_info` at `ORIGIN(FLASH) + _keel_fw_info_offset` with `KEEP(*(.fw_info))` and `KEEP(*(.note.gnu.build-id))`.
3. Export `_sram_start`/`_sram_end` from usable `RAM`, place `._stack (NOLOAD)` at the **bottom** of `RAM`, and pin 32-byte-aligned `.ram_handoff` / `.ram_fault` at the **top** of SRAM.
4. Declare explicit `PHDRS` (`text` R|X, `data` R|W) to satisfy `-Wl,--fatal-warnings`.

## 5. Faults, IRQs & RTOS Tuning

- Boot inspects faults non-destructively (`keel_bsp_peek_fault()`); only the target App consumes and clears (`keel_bsp_last_fault()`). Override weak `keel_bsp_fault_emergency_hook()` on safety-critical boards to disable actuators before fault reset.
- Hard real-time ISRs (priority `< configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`) must never call RTOS/`keel_osal_*_from_isr` APIs; communicate via lock-free `keel_ringbuf_t` or double-buffering.
- Put board-specific FreeRTOS overrides in `bsp/boards/<board>/cfg/freertos/freertos_port_cfg.h`; never edit shared `bsp/rtos/freertos/FreeRTOSConfig.h` for board settings.
