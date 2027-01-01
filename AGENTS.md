# AGENTS.md

`keel` is a copy-and-own MCU firmware starting point for 32-bit ISO C17 projects: a minimal runnable skeleton, a deterministic build/verification contract, and a minimal hardware/fault safety contract.

## Entry Points
- `core/`, `drivers/`, `middleware/` (`middleware/rtos/` is native-RTOS Zone B), `bsp/`, `targets/`, `tests/`, `tools/` (`check.py` gates)
- No global HAL/OSAL wrapper or built-in bootloader/OTA protocol; `bsp/` owns hardware and native RTOS access.
- Static allocation only; compiler/linker physics (`.ld ASSERT`, `--wrap`, `-Werror=stack-usage`) take precedence over script checks.
- `.fw_info` is a frozen 64 B little-endian ABI identity card; product OTA/security metadata belongs in product signed image headers; firmware build inputs must never reference `tools/`.
- Upstream `keel` contains only framework code common to nearly all targets, plus a small `demo_*` reference. Do not specially adapt it for downstream-specific problems, but keep the framework itself generally adaptable.

## Commands
```bash
cmake --preset <host_preset> && cmake --build --preset <host_preset>
ctest --test-dir build/<host_preset> --output-on-failure
python3 tools/check.py arch
python3 tools/check.py format --check
python3 tools/check.py ci --strict
```

`python3 tools/check.py arch --upstream` checks that this tree is still the upstream skeleton; only upstream CI should run it. A product tree fails it by adding a non-`demo_*` board, MCU, or target—do not widen `tools/check.py` allowlists to make that pass.
