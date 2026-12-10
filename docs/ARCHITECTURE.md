# Architecture & Structural Invariants

## 1. Layered DAG & OS Boundary

```text
targets/<t>/        ──> bsp/bsp*.h, [middleware/], [drivers/], core/, [FreeRTOS if allowed]
middleware/         ──> drivers/, core/                 (middleware/rtos/ may use native FreeRTOS)
drivers/            ──> core/
bsp/bsp*.h          ──> drivers/, core/                 (hardware-free contracts)
bsp/boards/<board>/ ──> bsp/bsp*.h, drivers/, bsp/mcu/<mcu>/, core/   (never targets/* or sibling boards)
bsp/mcu/<mcu>/      ──> core/, third_party/                           (never targets/* or bsp/boards/*)
bsp/rtos/<rtos>/    ──> core/, third_party/
```

- **Flat layout**: `.h` and `.c` live side-by-side per layer, included by repo-root path (`#include "core/log.h"`).
- **Two-zone OS isolation**:
  - **Zone A** (`core/`, `drivers/`, portable `middleware/`): strictly OS- and hardware-agnostic; never includes RTOS or vendor SDK headers.
  - **Zone B** (RTOS-enabled `targets/<t>/` and `middleware/rtos/`): may call native RTOS APIs directly while remaining free of vendor SDK and board/MCU headers.
- **No global HAL**: Reusable `drivers/` stay passive via injected `*_ops_t` callbacks; `bsp/` talks directly to native vendor SDKs.
- **Target isolation**: `targets/<A>/` never includes `targets/<B>/`. Each `targets/<t>/target.cmake` declaratively whitelists `KEEL_TARGET_ALLOWED_OSAL`, `KEEL_TARGET_USE_DRIVERS`, `KEEL_TARGET_USE_MIDDLEWARE`, `KEEL_BOARD_MODULES`, `KEEL_TARGET_LOG_LEVEL`, and `KEEL_TARGET_STACK_LIMIT`.
- **Read-only `third_party/`**: Included as `SYSTEM`, compiled with `-w`, never formatted or modified in place.

## 2. Multi-Firmware Lifecycle & Binary ABI

Bootloaders and applications are always **independently linked executables** with zero shared syscall/jump tables. Cross-firmware compatibility relies solely on three frozen contracts:

1. **Fixed-Offset Firmware Identity (`core/fw_info.h`, 128 B)**:
   - Linked at `ORIGIN(FLASH) + _keel_fw_info_offset` (verified by linker `ASSERT`).
   - Self-describing via `abi_major` + `struct_size` (`FW_INFO_HAS_FIELD()`, `fw_info_decode_raw()`), never manual minor-version counters.
2. **Self-Sizing Handoff Packet (`core/boot_handoff.h`)**:
   - Frozen 20-byte header with `crc32` at offset `16` covering `[0..15] + [20..struct_size)`.
   - Append-only forever: existing offsets never change; `struct_size` is compiler-populated (`BOOT_HANDOFF_HAS_FIELD()`); `boot_caps` is derived at compile time from Boot's `BOOT_FEAT_*` flags.
3. **Two-Tier Retained State & Transitions**:
   - **Tier 1 (Backup registers, `token` + `~token`)**: Survives SRAM-loss low-power modes; carries target owner, wakeup/boot mode, unconfirmed attempt counter, and confirmed flag.
   - **Tier 2 (Fixed top-of-SRAM, 32-byte aligned)**: Separate `RAM_FAULT` (always reserved; Boot peeks non-destructively, App consumes and clears) and `RAM_HANDOFF` (multi-firmware only; `0 B` in standalone).
   - **Transition topology**: Only `Boot -> App` jumps directly (after masking IRQs, resetting SysTick/NVIC, updating VTOR, and setting MSP). `App <-> App` and `App -> Boot` always use soft reset (`bsp_boot_reboot_to`) so peripherals reset atomically.

## 3. Modular BSP & Build Governance

- **Single source of truth for memory**: `bsp/boards/<board>/memory_map.cmake` declares physical Flash/RAM bounds, retained sizes, and `EXEC`/`DATA` slots (with `FW_ID`). `cmake/keel_memory_map.cmake` validates alignment/non-overlap at configure time and generates `keel_memory_regions.ld` and private `keel_memory_map.h` (`KEEL_MEM_LOOKUP_EXEC_SLOT`).
- **Selective board assembly**: `board_core.c` contains zero App peripheral ISRs; domain modules (`diag`, `led`, `stage_default`, etc.) compile only when listed in `KEEL_BOARD_MODULES`. Standalone builds link weak `bsp_boot_*` defaults from `bsp/bsp_boot_weak.c`.
- **Uniform target policy**: One preset = one isolated `build/<preset>/` directory. `keel_target_policy` applies `LOG_COMPILE_LEVEL` and `-Wstack-usage` uniformly across all self-owned firmware libraries (when `KEEL_TARGET_LOG_LEVEL="NONE"`, `core/log.c` is excluded from embedded targets).
- **Reproducible builds**: `-fmacro-prefix-map` and `-fdebug-prefix-map` strip host paths; tagged artifacts include Git hash and dirty state.

## 4. Target Design Envelope

- **Language**: Strict ISO **C17** (`CMAKE_C_EXTENSIONS OFF`), with C++17 header compatibility verified on host.
- **Architecture**: 32-bit flat-address-space MCUs with `CHAR_BIT == 8` (out of scope: 8-bit/segmented MCUs and non-8-bit-`char` DSPs).
- **Memory discipline**: Static allocation only; zero dynamic heap enforced at link time; all boundaries machine-verified via `tools/check.py`.
