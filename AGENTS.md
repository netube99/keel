# AGENTS.md

`keel` is a copy-and-own MCU firmware starting point for 32-bit ISO C17 projects: a minimal runnable skeleton, a deterministic build/verification contract, and a minimal hardware/fault safety contract.

## Entry Points
- `core/`, `drivers/`, `middleware/` (`middleware/rtos/` is native-RTOS Zone B), `bsp/`, `targets/`, `tests/`, `tools/check.py`
- No global HAL/OSAL wrapper or built-in bootloader/OTA protocol; `bsp/` owns hardware and native RTOS access.
- Static allocation only; compiler/linker physics (`.ld ASSERT`, `--wrap`, `-Werror=stack-usage`) take precedence over script checks.

## Commands
```bash
cmake --preset <host_preset> && cmake --build --preset <host_preset>
ctest --test-dir build/<host_preset> --output-on-failure
python3 tools/check.py arch --upstream
python3 tools/check.py format --check
python3 tools/check.py ci --strict
```
