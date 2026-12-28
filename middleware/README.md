# middleware/ — Protocols, Algorithms & Services

- **Scope**: Product-reusable protocols, state machines, storage, DSP, and application services (supports domain subdirectories such as `middleware/proto/`).
- **Zone A** (`middleware/`): Strictly OS- and hardware-agnostic; `#include` only `core/`, `drivers/`, `middleware/`, and C17 standard headers (no vendor SDK, third-party, or native RTOS headers).
- **Zone B** (`middleware/rtos/`): May `#include` native FreeRTOS headers directly (`FreeRTOS.h`, `task.h`, `queue.h`, `semphr.h`, etc.). Target wiring requires `KEEL_TARGET_RUNTIME=freertos`; host tests referencing `rtos/*` entries require `KEEL_HOST_FREERTOS=ON` and link `keel_rtos`.
- **Concurrency**: Zone A stays OS-free. Expose optional `lock_fn` / `unlock_fn` hooks (`NULL` on baremetal) for multi-task shared state.
- **Wiring**: Opt in per target via `KEEL_TARGET_MIDDLEWARE` in `targets/<t>/target.cmake` (layer-relative entries: `proto/frame` compiles `middleware/proto/frame.c`; `rtos/task_pool` compiles `middleware/rtos/task_pool.c`).
