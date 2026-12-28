# middleware/ — Protocols, Algorithms & Services (Zone A)

- **Scope**: Product-reusable, OS- and hardware-agnostic protocols, state machines, storage, DSP, and application services (supports domain subdirectories such as `middleware/proto/`).
- **Include boundary**: `#include` only `core/`, `drivers/`, `middleware/`, and C17 standard headers. Never include `bsp/`, vendor SDKs, or native RTOS headers.
- **Concurrency**: Stay OS-free. Expose optional `lock_fn` / `unlock_fn` hooks (`NULL` on baremetal) for multi-task shared state; RTOS-native modules are a downstream copy edit (extend CMake/check rules in your product repo).
- **Wiring**: Opt in per target via `KEEL_TARGET_MIDDLEWARE` in `targets/<t>/target.cmake` (layer-relative entries: `proto/frame` compiles `middleware/proto/frame.c`).
