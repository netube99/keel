# middleware/ — Protocols, Algorithms & Services

- **Scope**: Product-reusable protocols, state machines, storage, DSP, and application services (supports domain subdirectories such as `middleware/proto/`).
- **Two-Zone boundary**:
  - **Zone A** (`middleware/`): Strictly OS- and hardware-agnostic. `#include` only `core/`, `drivers/`, `middleware/`, and C17 standard headers. For multi-task shared state, expose optional `lock_fn` / `unlock_fn` hooks (`NULL` on baremetal).
  - **Zone B** (`middleware/rtos/`): May `#include` native FreeRTOS headers directly (`FreeRTOS.h`, `task.h`, `queue.h`, `semphr.h`, etc.) for RTOS-only services without an OSAL wrapper.
- **Wiring**: Opt in per target via `KEEL_TARGET_MIDDLEWARE` in `targets/<t>/target.cmake` (layer-relative entries: `proto/frame` compiles `middleware/proto/frame.c`).
