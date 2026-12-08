# keel — Embedded MCU Software Development & Engineering Management System

`keel` is an end-to-end **software engineering and multi-firmware development management system** for 32-bit MCUs. Like a ship's keel, it provides the structural backbone that governs how embedded software is organized, built, verified, and evolved across the full lifespan of real mass-produced hardware—from a single standalone firmware to multi-firmware (`boot` + `app1` + `app2`), multi-board, and multi-revision product lines.

Its guiding philosophy is **restraint, practicality, and discipline**: enforce reliability through compiler, linker, and build-system physics rather than heavy frameworks, global HAL wrappers, or vendor IDE lock-in.

## What `keel` Manages

1. **Unified Multi-Firmware & Multi-Hardware Organization**
   - Organizes shared software assets (core primitives, passive device drivers, portable middleware, read-only third-party SDKs/RTOS) alongside isolated firmware units under `targets/`.
   - Scales seamlessly from a single standalone application to multi-firmware products without copy-pasting repositories or rewriting project structure.
   - Manages multiple MCU families, boards, and PCB revisions cleanly inside one codebase with zero vendor GUI code-generator backdoors.

2. **Long-Term Production Lifecycle & Cross-Version Compatibility**
   - Decouples the lifecycles of field-frozen bootloaders and rapidly iterating applications: each firmware unit owns an independent version, identity record, dependency whitelist, and build domain.
   - Connects bootloaders and applications strictly through a tiny, append-only binary contract (fixed-offset CRC, compiler-computed structure sizing, code-derived capability flags) and invariant top-of-SRAM / backup-register retention—ensuring old factory bootloaders and new OTA applications stay compatible over years of deployment.

3. **Hardware-Fact & Lifecycle Separation (Modular BSP)**
   - Declares physical hardware facts (pinouts and Flash/RAM partition layouts) once as a single source of truth, eliminating duplicated linker scripts and address drift.
   - Separates physical board capabilities from per-firmware peripheral assembly and startup policy—preventing application interrupts from leaking into the bootloader and naturally supporting non-linear hardware modes such as low-power Standby fast-wakeup, crash-record preservation across resets, soft-reset app switching, and automatic rollback.

4. **Host-First Verification & Automated Quality Governance**
   - Runs business logic, baremetal/FreeRTOS concurrency, binary ABI compatibility (frozen golden-byte vectors), and bootloader wakeup/rollback state machines natively on the host with ASan/UBSan before touching hardware.
   - Enforces BARR-C:2018 formatting, `clang-tidy`, strict `-Werror`, per-function stack budgets, zero dynamic heap, and machine-checked horizontal/vertical dependency boundaries on every commit—keeping the codebase safe against architectural erosion for both human teams and AI collaborators.

For detailed architectural invariants and coding rules, see [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [docs/CODING_STYLE.md](docs/CODING_STYLE.md).

## Built-in Presets

- **Host Simulation & CI Guardrails**:
  - `host_sim` / `host_sim_freertos` / `host_sim_asan`: Native host app builds covering baremetal, FreeRTOS LTS (POSIX), unit/ABI tests, and ASan + UBSan.
  - `host_sim_boot`: Native host bootloader build covering retention, Standby fast-wakeup, fault preservation, and rollback tests.
- **Reference Hardware Demos (`demo_` prefixed to stay separate from product code)**:
  - `demo_at_start_l021`: Single-firmware baremetal demo on Artery AT-START-L021 (Cortex-M0+).
  - `demo_at_start_l021_boot`: Minimal baremetal bootloader demo (isolated from RTOS, middleware, and app peripherals).
  - `demo_at_start_l021_app`: Full-feature slotted app demo combining FreeRTOS LTS, dual UART + SEGGER RTT diagnostics, and automatic vector-table relocation.

## Prerequisites

- `cmake` (>= 3.21), `ninja`, `python3`
- Host **C17** compiler (`gcc` / `clang`) for host simulation
- `arm-none-eabi-gcc` (**C17**) for ARM Cortex-M demos
- `clang-format` & `clang-tidy` for static checks
- `pyocd` for CMSIS-DAP flashing

## Clone with Submodules

Third-party dependencies are managed as read-only Git submodules. The reference MCU SDK is opt-in (`update = none`) so default clones stay fast and clean:

```bash
# Default clone (fetches FreeRTOS LTS + SEGGER RTT; skips the optional demo MCU SDK)
git clone --recursive <repo-url>

# Opt in only when building the AT-START-L021 hardware demo:
git submodule update --init --checkout third_party/at32l021_sdk
```

## Build, Run & Verify

### 1. Host Simulation & Tests
```bash
# Baremetal app + unit & ABI compatibility tests
cmake --preset host_sim && cmake --build --preset host_sim
./build/host_sim/host_sim_rev1_0_app --cycles=3
ctest --test-dir build/host_sim --output-on-failure

# FreeRTOS LTS multi-task simulation + concurrency tests
cmake --preset host_sim_freertos && cmake --build --preset host_sim_freertos
./build/host_sim_freertos/host_sim_rev1_0_app --cycles=3
ctest --test-dir build/host_sim_freertos --output-on-failure

# Bootloader lifecycle simulation (Standby fast-wakeup, fault preservation, rollback)
cmake --preset host_sim_boot && cmake --build --preset host_sim_boot
./build/host_sim_boot/host_sim_rev1_0_boot --cycles=1
ctest --test-dir build/host_sim_boot --output-on-failure
```

### 2. Reference Hardware Demo (`demo_at_start_l021`)
```bash
# Single-firmware standalone baremetal
cmake --preset demo_at_start_l021 && cmake --build --preset demo_at_start_l021

# Multi-firmware: Bootloader + Full-featured Slotted App (FreeRTOS + UART/RTT)
cmake --preset demo_at_start_l021_boot && cmake --build --preset demo_at_start_l021_boot
cmake --preset demo_at_start_l021_app  && cmake --build --preset demo_at_start_l021_app
```

### 3. Flash
```bash
cmake --build --preset demo_at_start_l021 --target flash
# Multi-firmware slot targets automatically use sector erase so flashing app never wipes boot:
cmake --build --preset demo_at_start_l021_boot --target flash
cmake --build --preset demo_at_start_l021_app  --target flash
```

### 4. Automated Quality Gates (BARR-C:2018)
```bash
# Format check + dependency boundary check + clang-tidy across all presets
python3 tools/check.py all

# Full local CI (format, lint, -Werror builds for all presets, host runs, ctest)
python3 tools/check.py ci

# Per-function stack usage report from GCC .su files
python3 tools/check.py stack
```

## Starting a Product Project

- **Detach the hardware demo**: Remove `demo_at_start_l021*` entries from `CMakePresets.json` (keeping the `demo_*` board/MCU directories as non-compiled reference implementations; see [AGENTS.md](AGENTS.md)).
- **Single-firmware product**: Delete `targets/boot/` and remove the multi-firmware presets from `CMakePresets.json`; the remaining target automatically builds as a standalone full-Flash firmware.
- **Multi-firmware product**: Add new firmware units under `targets/`, declare their Flash slots in your board's `memory_map.cmake`, and add a short preset entry in `CMakePresets.json`.
