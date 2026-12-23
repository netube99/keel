# drivers/ — Passive Reusable Device Drivers (Zone A)

- **Scope**: Chip- and board-agnostic peripheral/sensor drivers (e.g., `drivers/imu.c` or domain subdirectories like `drivers/sensor/imu.c`), plus shared `*_ops_t` bus/transport contracts implemented by `bsp/` and consumed by `middleware/`.
- **Include boundary**: `#include` only `core/`, `drivers/`, and C17 standard headers. Never include `bsp/`, vendor SDKs, or RTOS headers.
- **Concurrency & I/O**: Stay passive and synchronous via injected `*_ops_t` callbacks (e.g., `ops->xfer(ctx, tx, rx, len, timeout_ms)`) and `core/port.h` timebase primitives. Do not invent a global `hal/` layer or wrap simple board GPIOs.
- **Wiring**: Opt in per target via `KEEL_TARGET_DRIVERS` in `targets/<t>/target.cmake` (layer-relative entries: `sensor/imu` compiles `drivers/sensor/imu.c`).
- **Host testing**: Inject lightweight, deterministic in-memory `*_ops_t` stubs under `tests/` to cover driver state machines, timeouts, and error recovery without mocking vendor SDKs or registers.
